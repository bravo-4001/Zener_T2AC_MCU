#include <stdbool.h>
#include "string.h"
#include "wifi_task.h"
#include "wifi_state.h"
#include "wifi_globals.h"
#include "wifi_storage.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"

#include "nvs_flash.h"
#include "esp_netif.h"
#include "esp_event.h"
#include "esp_wifi.h"
#include "wifi_ping.h"
#include "../../main/main.h"

static const char *TAG = "WiFiTask";

static TickType_t s_last_ping_tick   = 0;
static int        s_ping_fail_streak = 0;
static volatile bool         s_task_running = false;
static volatile wifi_state_e s_state        = WIFI_STATE_BOOT_UP;
static TaskHandle_t          s_task_handle  = NULL;
static TickType_t            s_scan_entry_tick = 0;
static esp_netif_t          *s_netif        = NULL;
static TickType_t s_last_connect_attempt_tick = 0;
bool       s_changing_disconnected     = false;
bool            s_scan_started   = false;
volatile bool   s_scan_done      = false;

int   s_chg_attempts       = 0;
bool  s_in_fallback        = false;
static char  s_backup_ssid[WIFI_SSID_MAX_LEN + 1] = {0};
static char  s_backup_pass[WIFI_PASS_MAX_LEN + 1] = {0};

static void start_scan_once(void);
static void harvest_scan_results(void);

static void copy_ssids(uint8_t* from, uint8_t* to, uint8_t len){
    for(uint8_t i=0; i<len; i++){
        to[i] = from[i];
    }
}

// Load "current" creds from NVS only if globals are empty
static void load_creds_from_nvs_if_empty(void)
{
    if (SSID[0] != '\0') return;

    char s[WIFI_SSID_MAX_LEN + 1] = {"Zorba"};
    char p[WIFI_PASS_MAX_LEN + 1] = {"1234qwer"};

    if (wifi_storage_load_current(s, p)) {
        strncpy(SSID, s, WIFI_SSID_MAX_LEN);
        SSID[WIFI_SSID_MAX_LEN] = '\0';
        strncpy(Password, p, WIFI_PASS_MAX_LEN);
        Password[WIFI_PASS_MAX_LEN] = '\0';
        ESP_LOGI(TAG, "loaded SSID from NVS: \"%s\"", SSID);
    } else {
        ESP_LOGI(TAG, "no saved SSID in NVS");
    }
}

static bool have_ssid(void) {
    return (SSID[0] != '\0'); // non-empty SSID means we can attempt connect
}

static void wifi_connect_with_globals(void) {
    wifi_config_t cfg;
    memset(&cfg, 0, sizeof(cfg));
    // copy SSID/password into cfg.sta.*, ensuring null-termination
    strncpy((char*)cfg.sta.ssid,     SSID,     sizeof(cfg.sta.ssid) - 1);
    strncpy((char*)cfg.sta.password, Password, sizeof(cfg.sta.password) - 1);

    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &cfg));
    ESP_LOGI(TAG, "connecting to SSID=\"%s\"", (const char*)cfg.sta.ssid);

    esp_err_t err = esp_wifi_connect();
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "esp_wifi_connect() called successfully");
    } else if (err == ESP_ERR_WIFI_CONN) {
        ESP_LOGW(TAG, "WiFi already connecting, skipping esp_wifi_connect()");
    } else {
        ESP_LOGE(TAG, "esp_wifi_connect() failed: %s", esp_err_to_name(err));
    }
    //ESP_ERROR_CHECK(esp_wifi_connect());
    s_last_connect_attempt_tick = xTaskGetTickCount();
}

static bool connect_retry_due(TickType_t now) {
    return (now - s_last_connect_attempt_tick) >= pdMS_TO_TICKS(WIFI_CONNECT_RETRY_PERIOD_MS);
}

/* --- event handlers: keep them tiny --- */
static void on_wifi_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg; (void)base; (void)data;
    switch (id) {
        case WIFI_EVENT_STA_START:
            ESP_LOGI(TAG, "WIFI_EVENT_STA_START");
            break;
        case WIFI_EVENT_STA_CONNECTED:
            ESP_LOGI(TAG, "WIFI_EVENT_STA_CONNECTED");
            //Wifi_Connected
            notification_state = CONNECTION_RESULT_DATA_FRAME;
            break;
        case WIFI_EVENT_STA_DISCONNECTED:
            ESP_LOGW(TAG, "WIFI_EVENT_STA_DISCONNECTED");
            //Wifi_DisConnected
            notification_state = CONNECTION_RESULT_DATA_FRAME;
            connectedToSSID = false;
            googlePingFine  = false;
            break;
        case WIFI_EVENT_SCAN_DONE:
            ESP_LOGI(TAG, "WIFI_EVENT_SCAN_DONE");
            s_scan_done = true;
            //Provide the Output to the BLE
            break;

        default:
            break;
    }
}

static void on_ip_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg; (void)base; (void)data;
    if (id == IP_EVENT_STA_GOT_IP) {
        ESP_LOGI(TAG, "IP_EVENT_STA_GOT_IP");
        connectedToSSID = true;   // got IP == “connected” in our definition
        /* keep "current" creds fresh in NVS so fallback has something real */
        wifi_storage_save_current(SSID, Password);
    }
}

static void start_scan_once(void)
{
    // ensure we’re not connected (your spec: do NOT stay connected while scanning)
    esp_wifi_disconnect();  // ignore return; harmless if already disconnected

    wifi_scan_config_t cfg = { 0 };
    cfg.ssid        = NULL;                     // all SSIDs
    cfg.bssid       = NULL;                     // any BSSID
    cfg.channel     = 0;                        // all channels
    cfg.show_hidden = false;                    // ignore hidden
    cfg.scan_type   = WIFI_SCAN_TYPE_ACTIVE;
    cfg.scan_time.active.min = 50;              // ms, per channel
    cfg.scan_time.active.max = 120;             // ms, per channel

    esp_err_t err = esp_wifi_scan_start(&cfg, false);  // non-blocking
    if (err == ESP_OK) {
        s_scan_started = true;
        ESP_LOGI(TAG, "WiFi scan started");
    } else {
        ESP_LOGE(TAG, "scan start failed: %s", esp_err_to_name(err));
        // don’t flip s_scan_started; we’ll retry next loop if still in SCANNING
    }
}

static void harvest_scan_results(void)
{
    ssid_index = 0;
    uint16_t total = 0;
    esp_wifi_scan_get_ap_num(&total);
    ESP_LOGI("Wifi", "The total Value in Harves %d", total);
    if (total == 0) {
        numberOfAccessPoints = 0;
        for (int i = 0; i < WIFI_SSID_LIST_MAX; ++i) ssidList[i][0] = '\0';
        listAccessPoints = false;  // consumed
        ESP_LOGI(TAG, "scan complete: 0 APs");
        return;
    }

    if (total > WIFI_SCAN_MAX_APS) total = WIFI_SCAN_MAX_APS;
    wifi_ap_record_t rec[WIFI_SCAN_MAX_APS];
    if (esp_wifi_scan_get_ap_records(&total, rec) != ESP_OK) {
        ESP_LOGW(TAG, "scan_get_ap_records failed");
        return;
    }

    // Deduplicate by SSID, keep best RSSI per SSID
    typedef struct { char ssid[WIFI_SSID_MAX_LEN + 1]; int8_t rssi; } ssid_best_t;
    ssid_best_t uniq[WIFI_SCAN_MAX_APS];
    int uniq_n = 0;

    for (int i = 0; i < total; ++i) {
        if (rec[i].ssid[0] == '\0') continue;  // skip hidden/empty
        // find existing
        int found = -1;
        for (int j = 0; j < uniq_n; ++j) {
            if (strncmp((const char*)rec[i].ssid, uniq[j].ssid, WIFI_SSID_MAX_LEN) == 0) {
                found = j; break;
            }
        }
        if (found >= 0) {
            if (rec[i].rssi > uniq[found].rssi) uniq[found].rssi = rec[i].rssi;
        } else if (uniq_n < WIFI_SCAN_MAX_APS) {
            strncpy(uniq[uniq_n].ssid, (const char*)rec[i].ssid, WIFI_SSID_MAX_LEN);
            uniq[uniq_n].ssid[WIFI_SSID_MAX_LEN] = '\0';
            uniq[uniq_n].rssi = rec[i].rssi;
            uniq_n++;
        }
    }

    // Sort by RSSI desc (simple selection sort; uniq_n is small)
    for (int i = 0; i < uniq_n; ++i) {
        int best = i;
        for (int j = i + 1; j < uniq_n; ++j)
            if (uniq[j].rssi > uniq[best].rssi) best = j;
        if (best != i) { ssid_best_t tmp = uniq[i]; uniq[i] = uniq[best]; uniq[best] = tmp; }
    }

    // Export top 8
    int out_n = uniq_n < WIFI_SSID_LIST_MAX ? uniq_n : WIFI_SSID_LIST_MAX;
    numberOfAccessPoints = out_n;
    for (int i = 0; i < out_n; ++i) {
        memcpy(ssidList[i], uniq[i].ssid, WIFI_SSID_MAX_LEN);
        ssidList[i][WIFI_SSID_MAX_LEN] = '\0';
    }
    for (int i = out_n; i < WIFI_SSID_LIST_MAX; ++i) ssidList[i][0] = '\0';

    // clear the trigger so we don’t re-enter automatically
    listAccessPoints = false;
    indicateToBLEScanDone = 1;
    ESP_LOGI(TAG, "scan complete: %d unique SSIDs (reporting %d)", uniq_n, out_n);
    for (int i = 0; (i < WIFI_SSID_LIST_MAX) && (i < total); i++) 
    {
        //printf(" Debug1 \n");
        copy_ssids((uint8_t*)rec[i].ssid, (uint8_t*)ssidList[i],20);
        ESP_LOGI("WIFI_TAG", "SSID \t\t%s", ssidList[i]);
        //notification_state = SEND_NAP;
    }
}

/* --- small helper: state entry logging + timers --- */
static void state_enter(wifi_state_e ns)
{
    if (s_state != ns) {
        ESP_LOGI(TAG, "state: %s -> %s", wifi_state_to_str(s_state), wifi_state_to_str(ns));
        s_state = ns;
        if (ns == WIFI_STATE_SCANNING) {
            s_scan_entry_tick = xTaskGetTickCount();
            s_scan_started    = false;
            s_scan_done       = false;

            // NEW: reset published scan outputs and "we’re-online" flags
            connectedToSSID = false;
            googlePingFine  = false;
            numberOfAccessPoints = 0;
            for (int i = 0; i < WIFI_SSID_LIST_MAX; ++i) {
                ssidList[i][0] = '\0';
            }
        }
        else if (ns == WIFI_STATE_CHANGING) {
            s_changing_disconnected = false;
            s_chg_attempts = 0;
            s_in_fallback  = false;
        }
        // snapshot the currently-known good creds as backup
        if (!wifi_storage_load_current(s_backup_ssid, s_backup_pass)) {
            // if NVS has nothing, fall back to whatever is in globals at the moment
            strncpy(s_backup_ssid, SSID, sizeof(s_backup_ssid) - 1);
            strncpy(s_backup_pass, Password, sizeof(s_backup_pass) - 1);
            s_backup_ssid[WIFI_SSID_MAX_LEN] = '\0';
            s_backup_pass[WIFI_PASS_MAX_LEN] = '\0';
        }
    }
}

/* --- task body: 1 Hz heartbeat, no real Wi-Fi logic yet --- */
static void WiFi_Task(void *arg)
{
    s_task_running = true;
    ESP_LOGI(TAG, "started on core %d, priority %d", xPortGetCoreID(), uxTaskPriorityGet(NULL));

    for (;;) {
        ESP_LOGI("Wifi","s_state is %d",s_state);
        ESP_LOGI("Wifi","List Access Points %u",listAccessPoints);
        switch (s_state) {

            case WIFI_STATE_BOOT_UP: {
                if (listAccessPoints)  { state_enter(WIFI_STATE_SCANNING);  break; }
                if (changeAccessPoint) { state_enter(WIFI_STATE_CHANGING);  break; }

                // If we already got IP (event), move to STEADY
                if (connectedToSSID)   { state_enter(WIFI_STATE_STEADY);    break; }

                // Else: attempt connect every 10 s if we have an SSID
                TickType_t now = xTaskGetTickCount();
                if (have_ssid() && connect_retry_due(now)) {
                    wifi_connect_with_globals();
                }
                break;
            }
            
            case WIFI_STATE_STEADY: {
                if (listAccessPoints)  { state_enter(WIFI_STATE_SCANNING);  break; }
                if (changeAccessPoint) { state_enter(WIFI_STATE_CHANGING);  break; }

                // If link dropped, fall back to reconnect loop
                if (!connectedToSSID)  { state_enter(WIFI_STATE_BOOT_UP);   break; }

                // Periodic internet check
                TickType_t now = xTaskGetTickCount();
                if ((now - s_last_ping_tick) >= pdMS_TO_TICKS(WIFI_PING_PERIOD_MS)) {
                    s_last_ping_tick = now;

                    bool ok = wifi_ping_google_com(WIFI_PING_TRIES, WIFI_PING_TIMEOUT_MS);
                    ESP_LOGI(TAG, "Ok Value: %u", ok);
                    googlePingFine = ok;

                    if (ok) {
                        s_ping_fail_streak = 0;
                    } else {
                        s_ping_fail_streak++;
                        ESP_LOGW(TAG, "internet check failed (%d/%d)", s_ping_fail_streak, WIFI_PING_FAIL_STREAK_FOR_RECONNECT);
                        if (s_ping_fail_streak >= WIFI_PING_FAIL_STREAK_FOR_RECONNECT) {
                            ESP_LOGW(TAG, "reconnecting due to repeated internet failures");
                            s_ping_fail_streak = 0;
                            state_enter(WIFI_STATE_BOOT_UP);  // reconnect cycle kicks in there
                        }
                    }
                }
                break;
            }

            case WIFI_STATE_CHANGING: {
                // 1) Ensure we disconnect once on entry
                if (!s_changing_disconnected) {
                    ESP_LOGI(TAG, "changing connection: forcing disconnect");
                    esp_wifi_disconnect();
                    s_changing_disconnected = true;

                    // backup "current" → "previous" in NVS (so fallback knows what to try)
                    wifi_storage_save_previous(s_backup_ssid, s_backup_pass);
                    break;
                }

                // 2) If not connected, attempt connect to NEW globals every 10 s
                if (!connectedToSSID) {
                    TickType_t now = xTaskGetTickCount();
                    if (have_ssid() && connect_retry_due(now)) {
                        s_chg_attempts++;
                        ESP_LOGI(TAG, "change attempt %d/%d", s_chg_attempts, CHG_FAIL_MAX_ATTEMPTS);
                        wifi_connect_with_globals();

                        // If too many failures → enter fallback mode
                        if (s_chg_attempts >= CHG_FAIL_MAX_ATTEMPTS) {
                            s_in_fallback = true;
                            // restore previous known-good into globals
                            strncpy(SSID,     s_backup_ssid, WIFI_SSID_MAX_LEN);
                            strncpy(Password, s_backup_pass, WIFI_PASS_MAX_LEN);
                            SSID[WIFI_SSID_MAX_LEN] = '\0';
                            Password[WIFI_PASS_MAX_LEN] = '\0';
                            ESP_LOGW(TAG, "change failed; falling back to previous SSID=\"%s\"", SSID);
                            // next loop will attempt connect with restored globals
                            s_last_connect_attempt_tick = xTaskGetTickCount() - pdMS_TO_TICKS(WIFI_CONNECT_RETRY_PERIOD_MS);
                        }
                    }
                    break;
                }

                // 3) We have IP on *something*: verify internet, then decide success vs fallback
                bool ok = wifi_ping_google_com(WIFI_PING_TRIES, WIFI_PING_TIMEOUT_MS);
                googlePingFine = ok;

                if (s_in_fallback) {
                    // In fallback mode, any success brings us back to steady
                    if (ok) {
                        changeAccessPoint = false;  // consumed
                        s_changing_disconnected = false;
                        ESP_LOGI(TAG, "fallback connection OK; returning to STEADY");
                        state_enter(WIFI_STATE_STEADY);
                    } else {
                        // force retry in 10 s
                        esp_wifi_disconnect();
                        s_last_connect_attempt_tick = xTaskGetTickCount();
                    }
                    break;
                }

                // Not in fallback: we’re validating the NEW network
                if (ok) {
                    // Success: persist NEW as "current" and promote previous has already been saved
                    wifi_storage_save_current(SSID, Password);
                    changeAccessPoint = false;  // consumed
                    s_changing_disconnected = false;
                    ESP_LOGI(TAG, "change successful; new SSID=\"%s\" persisted", SSID);
                    state_enter(WIFI_STATE_STEADY);
                } else {
                    // Internet failed on the new network → disconnect and let retry cadence continue
                    ESP_LOGW(TAG, "internet check failed on new network; will retry");
                    esp_wifi_disconnect();
                    s_last_connect_attempt_tick = xTaskGetTickCount();
                }
                break;
            }

            case WIFI_STATE_SCANNING: {
                // kick scan once on entry
                if (!s_scan_started) {
                    ESP_LOGI("WiFi","Starting Scan Once & s_scan_started and s_scan_done is %u , %u ",s_scan_started,s_scan_done);
                    start_scan_once();
                }

                // process results when done
                if (s_scan_done) {
                    s_scan_done = false;
                    harvest_scan_results();
                    // Stay in SCANNING until timeout or user requests change
                    // (we do NOT restart scan unless you want periodic refresh)
                }

                // Exit conditions
                if (changeAccessPoint) {
                    state_enter(WIFI_STATE_CHANGING);
                } else {
                    TickType_t now = xTaskGetTickCount();
                    if ((now - s_scan_entry_tick) >= pdMS_TO_TICKS(WIFI_SCAN_MAX_DURATION_MS)) {
                        state_enter(WIFI_STATE_STEADY);  // Option A: timeout → steady
                    }
                }
                break;
            }

            default:
                state_enter(WIFI_STATE_BOOT_UP);
                break;
        }
        vTaskDelay(pdMS_TO_TICKS(1000)); // ~1 Hz cadence
    }
}

void wifi_task_init(void)
{
    s_last_ping_tick   = 0;
    s_ping_fail_streak = 0;

    /* Netif + default event loop */
    ESP_ERROR_CHECK(esp_netif_init());
    esp_err_t err  = esp_event_loop_create_default();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_ERROR_CHECK(err);
    }

    /* Create default STA netif */
    s_netif = esp_netif_create_default_wifi_sta();
    ESP_ERROR_CHECK(s_netif ? ESP_OK : ESP_FAIL);

    /* Wi-Fi driver */
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    /* We’ll manage creds ourselves; don’t auto-load from NVS */
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start());

    s_last_connect_attempt_tick = 0;
    s_changing_disconnected     = false;

    /* Handlers */
    ESP_ERROR_CHECK(esp_event_handler_instance_register(
        WIFI_EVENT, ESP_EVENT_ANY_ID, &on_wifi_event, NULL, NULL));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(
        IP_EVENT, IP_EVENT_STA_GOT_IP, &on_ip_event, NULL, NULL));

    load_creds_from_nvs_if_empty();
    // allow an immediate first connect attempt in BOOT_UP
    s_last_connect_attempt_tick = xTaskGetTickCount() - pdMS_TO_TICKS(WIFI_CONNECT_RETRY_PERIOD_MS);

    s_state = WIFI_STATE_BOOT_UP;
    s_task_running = false;
    ESP_LOGI(TAG, "init complete");
}

void wifi_task_start(void)
{
    if (s_task_handle) {
        ESP_LOGW(TAG, "already running");
        return;
    }
    BaseType_t ok = xTaskCreatePinnedToCore(
        WiFi_Task, "WiFi_Task", WIFI_TASK_STACK_WORDS,
        NULL, WIFI_TASK_PRIORITY, &s_task_handle, WIFI_TASK_CORE_ID);
    if (ok != pdPASS) {
        s_task_handle = NULL;
        ESP_LOGE(TAG, "xTaskCreatePinnedToCore failed");
    }
}

void wifi_task_stop(void)
{
    if (s_task_handle) {
        vTaskDelete(s_task_handle);
        s_task_handle = NULL;
        s_task_running = false;
        ESP_LOGI(TAG, "stopped");
    }
}

bool        wifi_is_running(void) { return s_task_running; }
const char* wifi_state_str(void)  { return wifi_state_to_str(s_state); }
