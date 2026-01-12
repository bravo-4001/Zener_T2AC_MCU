#include <string.h>                         // for strlen(), memcmp()
#include <assert.h>                         // for assert()
#include <stdint.h>                         // for uint8_t, uint16_t, etc.
#include <stdbool.h>                        // for bool type
#include "nimble/ble.h"                     // for BLE definitions
#include "host/ble_hs.h"                    // for ble_hs_mbuf_from_flat, BLE_GATT_ACCESS_OP_WRITE_CHR, BLE_ATT_ERR_*
#include "host/ble_gatt.h"                  // for ble_gatt_access_ctxt
#include "services/gatt/ble_svc_gatt.h"     // (optional but common for GATT service macros)
#include "nvs_flash.h"
#include "nvs.h"
#include "../../main/main.h"

// Connection handle for INDICATEs (single central assumed)
uint16_t s_conn_handle = 0xFFFF;
uint8_t testCounter = 0;

// Requested target SSID (from 0x02). Used to decide 0x04 result.
char     s_req_ssid[WIFI_SSID_MAX_LEN + 1] = {0};

// A small timer to (a) send scan-count a moment after SCAN_DONE,
// and (b) poll for connection result after IP event / change request.
static esp_timer_handle_t s_scan_indicate_timer = NULL;
uint8_t s_next_read_idx   = 0;   // which SSID to return on next READ
uint8_t s_reads_remaining = 0;   // decremented each successful READ
bool s_have_pending_connect = false;
esp_timer_handle_t s_conn_poll_timer = NULL;
int  s_conn_poll_attempts = 0;

// #define CONN_POLL_PERIOD_MS    2000   // poll every 2s
// #define CONN_POLL_MAX_ATTEMPTS 8      // ~16s window

#define SCAN_INDICATE_DELAY_MS   150   // allow WiFi task to harvest results

#define FIRST_TIME_TAG      "First_Time"
#define SECURITY_TAG        "Security_Config"
static const char *BLE_TAG = "Service";
static const char *RFID_TAG = "RFID";
static const char *CHARGE_TAG = "Charging_Ses";
static const char *LLC_TAG = "LLC_DATA";
static const char *AC_CHARGE_TAG = "AC_DATA";


//Added by Dhruv 
uint8_t notification_state = NOT_SET;
bool notify_wifi_state = false;
bool notify_indicate_enabled = false;

void indicate_cmd_error(uint8_t cmd) {    // sends [cmd, 0x00]
    if (s_conn_handle == 0xFFFF || notify_wifi_handle == 0) return;
    uint8_t e[2] = { cmd, 0x00 };
    struct os_mbuf *om = ble_hs_mbuf_from_flat(e, sizeof e);
    if (om) {
        if (ble_gatts_indicate_custom(s_conn_handle, notify_wifi_handle, om) != 0) {
            os_mbuf_free_chain(om);
        }
    }
}

void indicate_conn_result(uint8_t ok) {           // [0x04, 0x01] or [0x04, 0x00]
    if (s_conn_handle == 0xFFFF || notify_wifi_handle == 0) return;
    uint8_t p[2] = { CONNECTION_RESULT_DATA_FRAME, ok ? 1 : 0 };
    struct os_mbuf *om = ble_hs_mbuf_from_flat(p, sizeof p);
    if (om) {
        if (ble_gatts_indicate_custom(s_conn_handle, notify_wifi_handle, om) != 0) {
            os_mbuf_free_chain(om);
        }
    }
    //Restart the ESP if connection is changed 
    if(ok)
        espResetAfterInternetConnectionChanged = true;
}

void indicate_status_min(void) {
    if (s_conn_handle == 0xFFFF || notify_wifi_handle == 0) return;

    if (connectedToSSID) {
        uint8_t buf[2 + WIFI_SSID_MAX_LEN + 1];
        buf[0] = CONNECTION_STATUS_DATA_FRAME;  // 0x05
        buf[1] = 1;
        size_t n = strnlen(SSID, WIFI_SSID_MAX_LEN);
        memcpy(&buf[2], SSID, n);
        buf[2 + n] = '\0';

        struct os_mbuf *om = ble_hs_mbuf_from_flat(buf, 2 + (uint16_t)n + 1);
        if (om) {
            if (ble_gatts_indicate_custom(s_conn_handle, notify_wifi_handle, om) != 0) {
                os_mbuf_free_chain(om);
            }
        }
    } else {
        uint8_t p[2] = { CONNECTION_STATUS_DATA_FRAME, 0 };
        struct os_mbuf *om = ble_hs_mbuf_from_flat(p, sizeof p);
        if (om) {
            if (ble_gatts_indicate_custom(s_conn_handle, notify_wifi_handle, om) != 0) {
                os_mbuf_free_chain(om);
            }
        }
    }
}

void indicate_scan_count(uint8_t count) {
    //if (s_conn_handle == 0xFFFF || notify_wifi_handle == 0) return;
    uint8_t p[2] = { START_SCAN_DATA_FRAME, count };   // [0x01, count]
    struct os_mbuf *om = ble_hs_mbuf_from_flat(p, sizeof p);
    if (om) {
        if (ble_gatts_indicate_custom(s_conn_handle, notify_wifi_handle, om) != 0) {
            os_mbuf_free_chain(om);
        }
    }
}

static uint16_t extract_uuid16_from_thrpt_uuid128(const ble_uuid_t *uuid)
{
    const uint8_t *u8ptr;
    uint16_t uuid16;

    u8ptr = BLE_UUID128(uuid)->value;
    uuid16 = u8ptr[12];
    uuid16 |= (uint16_t)u8ptr[13] << 8;
    return uuid16;
}

void print_bytes_(const uint8_t *bytes, int len)
{
    int i;
    for (i = 0; i < len; i++) {
        ESP_LOGI("Recv data", "%u", bytes[i]);
    }
}

static uint32_t extract_value(uint8_t* data, int start, int length) {
    char buffer[12] = {0};  // Enough for uint32_t ASCII strings
    memcpy(buffer, &data[start], length);
    return atoi(buffer);
}

// Notifications Function 
void send_firstTime_config_status_notification(uint16_t conn_handle, uint16_t chr_val_handle, uint8_t command_id, uint8_t status) {
    uint8_t notify_data[2];
    notify_data[0] = command_id;
    notify_data[1] = status;
    load_first_time_config_from_nvs();
    ESP_LOGI("Main","First Time Config Total Rated Power read from NVS = %s",firstTimeConfigData.totalRatedPowerValue);   

    struct os_mbuf *om = ble_hs_mbuf_from_flat(notify_data, sizeof(notify_data));
    if (!om) {
        ESP_LOGE(BLE_TAG, "Failed to allocate mbuf for config notification");
        return;
    }

    int rc = ble_gatts_notify_custom(conn_handle, chr_val_handle, om);
    if (rc != 0) {
        ESP_LOGE(BLE_TAG, "Notification failed for handle 0x%04X: rc=%d", chr_val_handle, rc);
    } else {
        ESP_LOGI(BLE_TAG, "Notified: Cmd=0x%02X, Status=%d on handle 0x%04X", command_id, status, chr_val_handle);
    }
}

void send_config_status_indication(uint16_t conn_handle, uint16_t chr_val_handle, uint8_t command_id, uint8_t status){
    uint8_t indicate_data[2];
    indicate_data[0] = command_id;
    indicate_data[1] = status;

    struct os_mbuf *ind = ble_hs_mbuf_from_flat(indicate_data, sizeof(indicate_data));
    if (!ind) {
        ESP_LOGE(BLE_TAG, "Failed to allocate mbuf for config");
        return;
    }

    int rc = ble_gatts_indicate_custom(conn_handle, chr_val_handle, ind);
    if (rc != 0) {
        ESP_LOGE(BLE_TAG, "Indication failed for handle 0x%04X: rc=%d", chr_val_handle, rc);
    } else {
        ESP_LOGI(BLE_TAG, "Indicated: Cmd=0x%02X, Status=%d on handle 0x%04X", command_id, status, chr_val_handle);
    }
}

void send_security_setting_notification(uint16_t conn_handle, uint16_t chr_val_handle, uint8_t command_id, uint8_t status) {
    uint8_t notify_data[2];
    notify_data[0] = command_id;
    notify_data[1] = status;

    struct os_mbuf *om = ble_hs_mbuf_from_flat(notify_data, sizeof(notify_data));
    if (!om) {
        ESP_LOGE(BLE_TAG, "Failed to allocate mbuf for security setting notification");
        return;
    }

    int rc = ble_gatts_notify_custom(conn_handle, chr_val_handle, om);
    if (rc != 0) {
        ESP_LOGE(BLE_TAG, "Notification failed for handle 0x%04X: rc=%d", chr_val_handle, rc);
    } else {
        ESP_LOGI(BLE_TAG, "Security setting notification sent: Cmd=0x%02X, Status=%d on handle 0x%04X", command_id, status, chr_val_handle);
    }
}

void send_config_status_notification(uint16_t conn_handle, uint16_t chr_val_handle, uint8_t command_id, uint8_t status) {
    uint8_t notify_data[2];
    notify_data[0] = command_id;
    notify_data[1] = status;
    printf("The status of chargerConfig is %d \n", status);    

    struct os_mbuf *om = ble_hs_mbuf_from_flat(notify_data, sizeof(notify_data));
    if (!om) {
        ESP_LOGE(BLE_TAG, "Failed to allocate mbuf for config notification");
        return;
    }

    int rc = ble_gatts_notify_custom(conn_handle, chr_val_handle, om);
    if (rc != 0) {
        ESP_LOGE(BLE_TAG, "Notification failed for handle 0x%04X: rc=%d", chr_val_handle, rc);
    } else {
        ESP_LOGI(BLE_TAG, "Notified: Cmd=0x%02X, Status=%d on handle 0x%04X", command_id, status, chr_val_handle);
    }
}

//Notify for RFID Config Status
void send_rfid_setting_notification(char* str_rfid, uint16_t conn_handle, uint16_t chr_val_handle, uint8_t command_id, uint8_t status, uint8_t noOfRfid) {
    uint8_t notify_data[25];
    notify_data[0] = command_id;
    notify_data[1] = status;
    notify_data[2] = strlen(str_rfid); // Length of RFID number

    if(noOfRfid == 1)
        memcpy(&notify_data[3], rfid_data.rfid_tag[noOfRfid-1], 15); // Copy RFID number (15 bytes)
    else if(noOfRfid == 2)
        memcpy(&notify_data[3], rfid_data.rfid_tag[noOfRfid-1], 15); // Copy RFID number (15 bytes)

    struct os_mbuf *om = ble_hs_mbuf_from_flat(notify_data, sizeof(notify_data));
    if (!om) {
        ESP_LOGE(BLE_TAG, "Failed to allocate mbuf for security setting notification");
        return;
    }

    int rc = ble_gatts_notify_custom(conn_handle, chr_val_handle, om);
    if (rc != 0) {
        ESP_LOGE(BLE_TAG, "Notification failed for RFID handle 0x%04X: rc=%d", chr_val_handle, rc);
    } else {
        ESP_LOGI(BLE_TAG, "RFID setting notification sent: Cmd=0x%02X, Status=%d on handle 0x%04X", command_id, status, chr_val_handle);
    }
}

//Notify for RFID Save Status
void send_rfid_nvs_notification(uint16_t conn_handle, uint16_t chr_val_handle, uint8_t command_id, uint8_t status) {
    uint8_t notify_data[2];
    notify_data[0] = command_id;
    notify_data[1] = status;

    struct os_mbuf *om = ble_hs_mbuf_from_flat(notify_data, sizeof(notify_data));
    if (!om) {
        ESP_LOGE(BLE_TAG, "Failed to allocate mbuf for security setting notification");
        return;
    }

    int rc = ble_gatts_notify_custom(conn_handle, chr_val_handle, om);
    if (rc != 0) {
        ESP_LOGE(BLE_TAG, "Notification failed for handle 0x%04X: rc=%d", chr_val_handle, rc);
    } else {
        ESP_LOGI(BLE_TAG, "RFID setting notification sent: Cmd=0x%02X, Status=%d on handle 0x%04X", command_id, status, chr_val_handle);
    }
}

//Notify Functions for CHARGING SESSION
//Function to Notify the App for charging session
void send_charging_session_notification_start_charging(uint16_t conn_handle, uint16_t chr_val_handle, uint8_t command_id, uint8_t status) {
    uint8_t notify_data[4];  // Max size including optional FTU byte
    uint8_t notify_len = 2;  // Start with command_id and status

    notify_data[0] = command_id;
    notify_data[1] = status;

    if (status == 1) {  // Only send FTU byte when status is 1
        ESP_LOGI("SERVICE","Entered Inside Status");
        notify_data[2] = (securitySetting.ftuMode == ENABLED) ? 0x01 : 0x00;
        notify_len = 3;
    }

    struct os_mbuf *om = ble_hs_mbuf_from_flat(notify_data, notify_len);
    if (!om) {
        ESP_LOGE(BLE_TAG, "Failed to allocate mbuf for charging session notification");
        return;
    }

    int rc = ble_gatts_notify_custom(conn_handle, chr_val_handle, om);
    if (rc != 0) {
        ESP_LOGE(BLE_TAG, "Notification failed for handle 0x%04X: rc=%d", chr_val_handle, rc);
    } else {
        ESP_LOGI(BLE_TAG, "Charging session notification sent: Cmd=0x%02X, Status=%d, FTU=%s",
                 command_id, status,
                 (status == 0x01) ? ((securitySetting.ftuMode == ENABLED) ? "Enabled" : "Disabled") : "N/A");
    }
}

void send_charging_session_notification_stop_charging(uint16_t conn_handle, uint16_t chr_val_handle, uint8_t command_id, uint8_t status) {
    uint8_t notify_data[2];
    notify_data[0] = command_id;
    notify_data[1] = status;

    struct os_mbuf *om = ble_hs_mbuf_from_flat(notify_data, sizeof(notify_data));
    if (!om) {
        ESP_LOGE(BLE_TAG, "Failed to allocate mbuf for security setting notification");
        return;
    }

    int rc = ble_gatts_notify_custom(conn_handle, chr_val_handle, om);
    if (rc != 0) {
        ESP_LOGE(BLE_TAG, "Notification failed for handle 0x%04X: rc=%d", chr_val_handle, rc);
    } else {
        ESP_LOGI(BLE_TAG, "Charging session notification sent: Cmd=0x%02X, Status=%d on handle 0x%04X", command_id, status, chr_val_handle);
    }
}

void send_charging_session_notification_other(uint16_t conn_handle, uint16_t chr_val_handle, uint8_t command_id, uint8_t status) {
    uint8_t notify_data[2];
    notify_data[0] = command_id;
    notify_data[1] = status;

    struct os_mbuf *om = ble_hs_mbuf_from_flat(notify_data, sizeof(notify_data));
    if (!om) {
        ESP_LOGE(BLE_TAG, "Failed to allocate mbuf for security setting notification");
        return;
    }

    int rc = ble_gatts_notify_custom(conn_handle, chr_val_handle, om);
    if (rc != 0) {
        ESP_LOGE(BLE_TAG, "Notification failed for handle 0x%04X: rc=%d", chr_val_handle, rc);
    } else {
        ESP_LOGI(BLE_TAG, "Charging session notification sent: Cmd=0x%02X, Status=%d on handle 0x%04X", command_id, status, chr_val_handle);
    }
}

void send_data_notification(uint16_t conn_handle, uint16_t attr_handle, uint8_t *data, uint16_t length)
{
    struct os_mbuf *om;

    // Allocate memory buffer for notification
    om = ble_hs_mbuf_from_flat(data, length);
    if (!om) {
        ESP_LOGE("SESSION_LOGS", "Failed to allocate memory for notification");
        return;
    }

    // Send notification to connected client
    int rc = ble_gattc_notify_custom(conn_handle, attr_handle, om);
    if (rc != 0) {
        ESP_LOGE("SESSION_LOGS", "Failed to send notification (rc=%d)", rc);
    } else {
        ESP_LOGI("SESSION_LOGS", "Session Notification sent successfully (length=%d)", length);
    }
}

void conn_poll_timer_cb(void *arg)
{
    (void)arg;
    if (!s_have_pending_connect) return;

    // Success = got IP AND internet OK AND we landed on the requested SSID
    bool success  = connectedToSSID && googlePingFine
                    && (strncmp(SSID, s_req_ssid, WIFI_SSID_MAX_LEN) == 0);

    // Fallback = changeAccessPoint cleared AND SSID != requested (WiFi mgr reverted)
    bool fallback = (!changeAccessPoint)
                    && (strncmp(SSID, s_req_ssid, WIFI_SSID_MAX_LEN) != 0);

    if (success) {
        s_req_ssid[0] = '\0'; 
        ESP_LOGE("Debug1","Code Entered into Success");
        indicate_conn_result(1);
        s_have_pending_connect = false;
        esp_timer_stop(s_conn_poll_timer);
        return;
    }
    if (fallback) {
        s_req_ssid[0] = '\0'; 
        ESP_LOGE("Debug1","Code Entered into fallback");
        indicate_conn_result(0);
        s_have_pending_connect = false;
        esp_timer_stop(s_conn_poll_timer);
        return;
    }
    if (++s_conn_poll_attempts >= CONN_POLL_MAX_ATTEMPTS) {
        s_req_ssid[0] = '\0'; 
        ESP_LOGE("Debug1","Code Entered into 3rd");
        indicate_conn_result(0);
        s_have_pending_connect = false;
        esp_timer_stop(s_conn_poll_timer);
        return;
    }
}

// -------- Services Implementation --------

int restricted_access_svr(uint16_t conn_handle, uint16_t attr_handle, struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    uint16_t uuid16;
    int rc;
    uint8_t payload[185] = {0};
    uuid16 = extract_uuid16_from_thrpt_uuid128(ctxt->chr->uuid);
    assert(uuid16 != 0);

    switch (uuid16)
    {
        case SERVER_SETTINGS_CHR:
        {
            if (ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR)
            {
                //Mobile App performs the Read from ESP32 
                uint8_t index = 0;
                ESP_LOGI("Connect_Config_TAG", "Reading SERVER_SETTINGS_CHR for conn_handle=%d", conn_handle);
                
                // URL 
                uint8_t url_len = strlen(connectionConfiguration.url_str);
                ESP_LOGI("Connect_Config_TAG", "URL: %s (len=%d)", connectionConfiguration.url_str, url_len);
                payload[index++] = url_len;
                memcpy(&payload[index], connectionConfiguration.url_str, url_len);
                index += url_len;

                //Host 
                uint8_t host_len = strlen(connectionConfiguration.host_str);
                ESP_LOGI("Connect_Config_TAG", "Host: %s (len=%d)", connectionConfiguration.host_str, host_len);
                payload[index++] = host_len;
                memcpy(&payload[index], connectionConfiguration.host_str, host_len);
                index += host_len;

                //Port 
                uint8_t port_len = strlen(connectionConfiguration.port_str);
                ESP_LOGI("Connect_Config_TAG", "Port: %s (len=%d)", connectionConfiguration.port_str, port_len);
                payload[index++] = port_len;
                memcpy(&payload[index], connectionConfiguration.port_str, port_len);
                index += port_len;

                //Websocket Connection
                uint8_t websocket_len = 1;
                ESP_LOGI("Connect_Config_TAG", "Ocpp Secure Status: %d", connectionConfiguration.ocpp_security);
                payload[index++] = websocket_len;
                payload[index++] = connectionConfiguration.ocpp_security;
                
                //OCPP Version
                uint8_t websocketVersion_len = 1;
                ESP_LOGI("Connect_Config_TAG", "Ocpp Version: %d", connectionConfiguration.ocpp_version);
                payload[index++] = websocketVersion_len;
                payload[index++] = connectionConfiguration.ocpp_version;

                //Tariff Length
                uint8_t tariff_len = strlen(connectionConfiguration.tariff_str);
                ESP_LOGI("Connect_Config_TAG", "Tariff: %s (len=%d)", connectionConfiguration.tariff_str, tariff_len);
                payload[index++] = tariff_len; 
                memcpy(&payload[index], connectionConfiguration.tariff_str, tariff_len);
                index += tariff_len;

                //Send the payload
                rc = os_mbuf_append(ctxt->om, payload, index);

                return rc == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
            }
            else if (ctxt->op == BLE_GATT_ACCESS_OP_WRITE_CHR)
            {
                //Handle updates(SET commands based on your first byte inside ctxt->om->om_data)
                if (ctxt->om->om_len < 1)
                {
                    return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;  // Indicate that this is invalid case and returns
                }
                uint8_t cmd = ctxt->om->om_data[0];
                switch (cmd)
                {
                    case SET_URL_COMMAND:{
                    if (ctxt->om->om_len >= 6) // Minimum length check
                    {
                        // write URL string
                        uint8_t url_len = ctxt->om->om_data[1];
                        if (url_len + 2 > ctxt->om->om_len) {
                            ESP_LOGE("BLE_PARSE", "URL too short: url_len=%d, om_len=%d", url_len, ctxt->om->om_len);
                            send_config_status_notification(conn_handle, notify_connection_Config_handle, SET_URL_COMMAND, 0);
                            break;
                        }
                        memcpy(connectionConfiguration.url_str, &ctxt->om->om_data[2], url_len);
                        connectionConfiguration.url_str[url_len] = '\0';
                        ESP_LOGW("Debug1","The value of Connection URL is %s",connectionConfiguration.url_str);

                        // Host string
                        uint8_t host_len_index = 2 + url_len;
                        if (host_len_index >= ctxt->om->om_len) {
                            ESP_LOGE("BLE_PARSE", "Host length index out of bounds: host_len_index=%d, om_len=%d", host_len_index, ctxt->om->om_len);
                            send_config_status_notification(conn_handle, notify_connection_Config_handle, SET_URL_COMMAND, 0);
                            break;
                        }

                        uint8_t host_len = ctxt->om->om_data[host_len_index];
                        if (host_len_index + 1 + host_len > ctxt->om->om_len) {
                            ESP_LOGE("BLE_PARSE", "Host string too short: host_len=%d, host_len_index=%d, om_len=%d", host_len, host_len_index, ctxt->om->om_len);
                            send_config_status_notification(conn_handle, notify_connection_Config_handle, SET_URL_COMMAND, 0);
                            break;
                        }

                        memcpy(connectionConfiguration.host_str, &ctxt->om->om_data[host_len_index + 1], host_len);
                        connectionConfiguration.host_str[host_len] = '\0';
                        ESP_LOGW("Debug1","The value of Connection Host is %s",connectionConfiguration.host_str);

                        // Port string
                        uint8_t port_len_index = host_len_index + 1 + host_len;
                        if (port_len_index >= ctxt->om->om_len) {
                            ESP_LOGE("BLE_PARSE", "Port length index out of bounds: port_len_index=%d, om_len=%d", port_len_index, ctxt->om->om_len);
                            send_config_status_notification(conn_handle, notify_connection_Config_handle, SET_URL_COMMAND, 0);
                            break;
                        }

                        uint8_t port_len = ctxt->om->om_data[port_len_index];
                        if (port_len_index + 1 + port_len > ctxt->om->om_len) {
                            ESP_LOGE("BLE_PARSE", "Port string too short: port_len=%d, port_len_index=%d, om_len=%d", port_len, port_len_index, ctxt->om->om_len);
                            send_config_status_notification(conn_handle, notify_connection_Config_handle, SET_URL_COMMAND, 0);
                            break;
                        }

                        memcpy(connectionConfiguration.port_str, &ctxt->om->om_data[port_len_index + 1], port_len);
                        connectionConfiguration.port_str[port_len] = '\0';
                        ESP_LOGW("Debug1","The value of Connection Port is %s",connectionConfiguration.port_str);

                        // OCPP security
                        uint8_t ocpp_security_len_index = port_len_index + 1 + port_len;
                        if (ocpp_security_len_index >= ctxt->om->om_len) {
                            ESP_LOGE("BLE_PARSE", "OCPP sec len index out of bounds: idx=%d, om_len=%d", ocpp_security_len_index, ctxt->om->om_len);
                            send_config_status_notification(conn_handle, notify_connection_Config_handle, SET_URL_COMMAND, 0);
                            break;
                        }

                        uint8_t ocpp_security_len = ctxt->om->om_data[ocpp_security_len_index];
                        connectionConfiguration.ocpp_security = ctxt->om->om_data[ocpp_security_len_index + 1];
                        ESP_LOGW("Debug1","The value of Connection Configuration in OCPP Security is %d",connectionConfiguration.ocpp_security);

                        // OCPP version
                        uint8_t ocpp_version_len_index = ocpp_security_len_index + 1 + ocpp_security_len;
                        if (ocpp_version_len_index >= ctxt->om->om_len) {
                            ESP_LOGE("BLE_PARSE", "OCPP version len index out of bounds: idx=%d, om_len=%d", ocpp_version_len_index, ctxt->om->om_len);
                            send_config_status_notification(conn_handle, notify_connection_Config_handle, SET_URL_COMMAND, 0);
                            break;
                        }

                        uint8_t ocpp_version_len = ctxt->om->om_data[ocpp_version_len_index];
                        if (ocpp_version_len != 1 || ocpp_version_len_index + 1 >= ctxt->om->om_len) {
                            ESP_LOGE("BLE_PARSE", "Invalid OCPP version len: len=%d, idx=%d, om_len=%d", ocpp_version_len, ocpp_version_len_index, ctxt->om->om_len);
                            send_config_status_notification(conn_handle, notify_connection_Config_handle, SET_URL_COMMAND, 0);
                            break;
                        }
                        connectionConfiguration.ocpp_version = ctxt->om->om_data[ocpp_version_len_index + 1];
                        ESP_LOGW("Debug1","The value of Connection Configuration in OCPP Version is %d",connectionConfiguration.ocpp_version);


                        //tariff string
                        uint8_t tariff_len_index = ocpp_version_len_index + 1 + ocpp_version_len;
                        if (tariff_len_index >= ctxt->om->om_len) {
                            ESP_LOGE("BLE_PARSE", "Tariff len index out of bounds: idx=%d, om_len=%d", tariff_len_index, ctxt->om->om_len);
                            send_config_status_notification(conn_handle, notify_connection_Config_handle, SET_URL_COMMAND, 0);
                            break;
                        }
                        uint8_t tariff_len = ctxt->om->om_data[tariff_len_index];
                        if (tariff_len_index + 1 > ctxt->om->om_len) {
                            ESP_LOGE("BLE_PARSE", "Tariff string too short: tariff_len=%d, tariff_len_index=%d, om_len=%d", tariff_len, tariff_len_index, ctxt->om->om_len);
                            send_config_status_notification(conn_handle, notify_connection_Config_handle, SET_URL_COMMAND, 0);
                            break;
                        }
                        memcpy(connectionConfiguration.tariff_str, &ctxt->om->om_data[tariff_len_index + 1], tariff_len);
                        connectionConfiguration.tariff_str[tariff_len] = '\0';
                        ESP_LOGW("Debug1","The value of Tarrif Amount is %s",connectionConfiguration.tariff_str);

                        save_server_settings_to_nvs();
                        data.url = FORM_MSG;
                        send_config_status_notification(conn_handle, notify_connection_Config_handle, SET_URL_COMMAND, 1);
                    } 
                    else 
                    {
                        ESP_LOGE("BLE_PARSE", "Payload too short: om_len=%d", ctxt->om->om_len);
                        send_config_status_notification(conn_handle, notify_connection_Config_handle, SET_URL_COMMAND, 0);
                    }
                    break;
                    }
                        
                    default:
                        return BLE_ATT_ERR_REQ_NOT_SUPPORTED;
                }
                return 0; // success
            }
            break;
        }

        case FIRST_TIME_CHR:
        {
        //Read can be implemented here 
        if (ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR)
        {
            load_first_time_config_from_nvs();
            uint8_t index = 0;
            // Log reading
            ESP_LOGI(FIRST_TIME_TAG, "Reading FIRST_TIME_CHR for conn_handle=%d", conn_handle);
            
            //Device Type
            uint8_t deviceType_len = 1;
            ESP_LOGI(FIRST_TIME_TAG, "Read Device Type : %d", firstTimeConfigData.deviceType);
            payload[index++] = deviceType_len;
            payload[index++] = firstTimeConfigData.deviceType;

            //Time 
            uint8_t time_len = strlen(firstTimeConfigData.time);
            ESP_LOGI(FIRST_TIME_TAG, "Read Time: %s (len=%d)", firstTimeConfigData.time, time_len);
            payload[index++] = time_len;
            memcpy(&payload[index], firstTimeConfigData.time, time_len);
            index += time_len;

            //Data
            uint8_t Date_len = 10;
            ESP_LOGI(FIRST_TIME_TAG, "Date: %s (len=%d)", firstTimeConfigData.date, Date_len);
            payload[index++] = Date_len;
            memcpy(&payload[index], firstTimeConfigData.date, Date_len);
            index += Date_len;

            //Connector Type

            payload[index++] = firstTimeConfigData.num_connector;   // Length (1 or 2)
            for (int i = 0; i < firstTimeConfigData.num_connector; i++) {
            payload[index++] = firstTimeConfigData.connector_types[i];
            ESP_LOGI(FIRST_TIME_TAG, "Connector[%d]: %d", i, firstTimeConfigData.connector_types[i]);
        }

            //Phases
            uint8_t phases_len = 1;
            ESP_LOGI(FIRST_TIME_TAG, "No of Phases: %d", firstTimeConfigData.noOfPhases);
            payload[index++] = phases_len;
            payload[index++] = firstTimeConfigData.noOfPhases;

            //PCM
            uint8_t pcm_len = 1;
            ESP_LOGI(FIRST_TIME_TAG, "No of PCM: %d", firstTimeConfigData.noOfPCM);
            payload[index++] = pcm_len;
            payload[index++] = firstTimeConfigData.noOfPCM;

            //Dynamic Power Sharing 
            uint8_t dps_len = 1;
            ESP_LOGI(FIRST_TIME_TAG, "Dynamic Power Sharing: %d", firstTimeConfigData.dynamicPowerSharing);
            payload[index++] = dps_len;
            payload[index++] = firstTimeConfigData.dynamicPowerSharing;        

            //Config Month
            // uint8_t month_len = 1;
            // ESP_LOGI(FIRST_TIME_TAG, "Config Month: %d", firstTimeConfigData.configMonth);
            // payload[index++] = month_len;
            // payload[index++] = firstTimeConfigData.configMonth;        

            // //Config Year
            // uint8_t year_len = 1;
            // ESP_LOGI(FIRST_TIME_TAG, "Config Year: %d", firstTimeConfigData.configYear);
            // payload[index++] = year_len;
            // payload[index++] = firstTimeConfigData.configYear;        

            //Total Rated Power Enum
            uint8_t trp_len = strlen(firstTimeConfigData.totalRatedPowerValue);
            ESP_LOGI(FIRST_TIME_TAG, "Total Rated Power: %s (len=%d)", firstTimeConfigData.totalRatedPowerValue, trp_len);
            payload[index++] = trp_len;
            memcpy(&payload[index], firstTimeConfigData.totalRatedPowerValue, trp_len);
            index += trp_len;

            //Serial Number
            uint8_t serial_len = strlen(firstTimeConfigData.serialNumber);
            ESP_LOGI(FIRST_TIME_TAG, "Serial Number: %s (len=%d)", firstTimeConfigData.serialNumber, serial_len);
            payload[index++] = serial_len;
            memcpy(&payload[index], firstTimeConfigData.serialNumber, serial_len);
            index += serial_len;

            //Send the payload
            rc = os_mbuf_append(ctxt->om, payload, index);
            return rc == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
        }
        //Write can be implemented here
        if (ctxt->op == BLE_GATT_ACCESS_OP_WRITE_CHR)
        {
            //Handle updates (SET commands based on your first byte inside ctxt->om->om_data)
            if (ctxt->om->om_len < 1)
            {
                return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
            }

            uint8_t status = 0x00;                  //Default to failure
            uint8_t cmd = ctxt->om->om_data[0];

            switch(cmd)
            {
            case SET_FIRST_TIME_DATA:                             // SET First Time
            {
                int index1 = 1;
                if (ctxt->om->om_len >= 2)
                {
                    // Receive Device Type
                    uint8_t len1 = ctxt->om->om_data[index1++];
                    if (len1 != 1){
                        ESP_LOGE("First-Time","Receive Device Type CASE FAILED len1");
                        goto code_failure;
                    }
                    firstTimeConfigData.deviceType = ctxt->om->om_data[index1++];
                    ESP_LOGI("First-Time","firstTimeConfigData.deviceType %d",firstTimeConfigData.deviceType);

                    //Read Time 
                    uint8_t time_len = ctxt->om->om_data[index1++];
                    ESP_LOGI("First-Time", "Parsed time_len = %d", time_len);
                    memcpy(firstTimeConfigData.time, &ctxt->om->om_data[index1], time_len);
                    firstTimeConfigData.time[time_len] = '\0';
                    ESP_LOGI("First-Time", "Parsed time is %s", firstTimeConfigData.time);
                    index1 += time_len;
                    
                    //Read Date 
                    uint8_t date_len = ctxt->om->om_data[index1++];
                    ESP_LOGI("First-Time", "Parsed date_len = %d", date_len);
                    if (index1 + date_len > ctxt->om->om_len) {
                        ESP_LOGE("First-Time", "Date length overflow! index1: %d, date_len: %d, total: %d",
                                index1, date_len, ctxt->om->om_len);
                        goto code_failure;
                    }
                    memcpy(firstTimeConfigData.date, &ctxt->om->om_data[index1], date_len);
                    firstTimeConfigData.date[date_len] = '\0';
                    ESP_LOGI("First-Time", "Parsed date = %s", firstTimeConfigData.date);
                    index1 += date_len;
                    //ESP_LOG_BUFFER_HEX_LEVEL("ByteDump", &ctxt->om->om_data[index1], 30, ESP_LOG_INFO);

                    // Connector Types (can be 1 or 2)
                    uint8_t conn_len = ctxt->om->om_data[index1++];
                    if (conn_len < 1 || conn_len > 2) {
                        ESP_LOGE("First-Time","Invalid number of connectors: %d", conn_len);
                        goto code_failure;
                    }
                    firstTimeConfigData.num_connector = conn_len;

                    for (int i = 0; i < conn_len; i++) {
                        if (index1 >= ctxt->om->om_len) {
                            ESP_LOGE("First-Time","Connector type overflow");
                            goto code_failure;
                        }
                        firstTimeConfigData.connector_types[i] = ctxt->om->om_data[index1++];
                        ESP_LOGI("First-Time","Connector[%d] = %u", i, firstTimeConfigData.connector_types[i]);
                    }
                    
                    //Phases Types
                    uint8_t len5 = ctxt->om->om_data[index1++];
                    if (len5 != 1){ 
                        ESP_LOGE("First-Time","Phases Types CASE FAILED ");
                        goto code_failure;
                    }
                    firstTimeConfigData.noOfPhases = ctxt->om->om_data[index1++];
                    ESP_LOGI("First-Time","firstTimeConfigData.noOfPhases %d",firstTimeConfigData.noOfPhases);

                    //No of Power Converter Modules Types
                    uint8_t len6 = ctxt->om->om_data[index1++];
                    if (len6 != 1){ 
                        ESP_LOGE("First-Time","No of Power Converter Modules CASE FAILED ");
                        goto code_failure;
                    }
                    firstTimeConfigData.noOfPCM = ctxt->om->om_data[index1++];
                    ESP_LOGI("First-Time","firstTimeConfigData.noOfPCM %d",firstTimeConfigData.noOfPCM);

                    //Dynamic Power Sharing Types
                    uint8_t len7 = ctxt->om->om_data[index1++];
                    if (len7 != 1){  
                        goto code_failure;
                    }
                    firstTimeConfigData.dynamicPowerSharing = ctxt->om->om_data[index1++];
                    ESP_LOGI("First-Time","firstTimeConfigData.dynamicPowerSharing %d",firstTimeConfigData.dynamicPowerSharing);

                    //No of configMonth Types
                    // uint8_t len8 = ctxt->om->om_data[index1++];
                    // if (len8 != 1){  
                    //     goto code_failure;
                    // }
                    // firstTimeConfigData.configMonth = ctxt->om->om_data[index1++];
                    // ESP_LOGI("First-Time","firstTimeConfigData.configMonth %d",firstTimeConfigData.configMonth);

                    // uint8_t len9 = ctxt->om->om_data[index1++];
                    // if (len9 != 1){  
                    //     goto code_failure;
                    // }
                    // firstTimeConfigData.configYear = ctxt->om->om_data[index1++];
                    // ESP_LOGI("First-Time","firstTimeConfigData.configYear %d",firstTimeConfigData.configYear);

                    // Read Total Rated Power (enum)
                    uint8_t trp_len = ctxt->om->om_data[index1++];
                    ESP_LOGI("First-Time", "Parsed trp_len = %d", trp_len);
                    memcpy(firstTimeConfigData.totalRatedPowerValue, &ctxt->om->om_data[index1], trp_len);
                    firstTimeConfigData.totalRatedPowerValue[trp_len] = '\0';
                    ESP_LOGW("First-Time", "Parsed Total Rated Power Value = %s", firstTimeConfigData.totalRatedPowerValue);
                    index1 += trp_len;
                    
                    //Read Serial Number 
                    uint8_t serial_len = ctxt->om->om_data[index1++];
                    ESP_LOGI("First-Time", "Parsed serial_len = %d", serial_len);
                    memcpy(firstTimeConfigData.serialNumber, &ctxt->om->om_data[index1], serial_len);
                    firstTimeConfigData.serialNumber[serial_len] = '\0';
                    ESP_LOGI("First-Time", "Parsed Serial Number = %s", firstTimeConfigData.serialNumber);
                    index1 += serial_len;
                    firstTimeConfigData.ftcSettingFlagDone = 1;
                    
                    save_firstTimeConfig_to_nvs();

                    send_firstTime_config_status_notification(conn_handle, notify_first_time_handle, SET_FIRST_TIME_DATA, 1);
                    break;

                code_failure:
                    send_firstTime_config_status_notification(conn_handle, notify_first_time_handle, SET_FIRST_TIME_DATA, 0);
                    break;
                }
                        else {
                            send_firstTime_config_status_notification(conn_handle, notify_first_time_handle, SET_FIRST_TIME_DATA, 0);
                        }
                        break;
                    } 
                }
            }
            break;
        }
        
        case SECURITY_SETTING_CHR:
        {
            //Read is being Implemented here
            if (ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR)
            {
                load_security_setting_from_nvs();
                uint8_t index = 0;
                // Log reading
                ESP_LOGI(SECURITY_TAG, "\033[95mReading SECURITY_SETTING_CHR for conn_handle=%d\033[0m", conn_handle);
                
                //Offline Pin
                uint8_t offlinePinlen = strlen(securitySetting.offline_pin);
                ESP_LOGI(SECURITY_TAG, "\033[95mRead Offline Pin : %s with length = %d\033[0m", securitySetting.offline_pin, offlinePinlen);
                payload[index++] = offlinePinlen;
                memcpy(&payload[index], securitySetting.offline_pin, offlinePinlen);
                index += offlinePinlen;

                //FTU Mode
                uint8_t ftuModeLen = 1;
                ESP_LOGI(SECURITY_TAG, "\033[95mFTU Mode: %d\033[0m", securitySetting.ftuMode);
                payload[index++] = ftuModeLen;      
                payload[index++] = securitySetting.ftuMode;

                //Charger Status 
                uint8_t chargerModelen = 1;
                ESP_LOGI(SECURITY_TAG, "\033[95mCharger Mode: %d\033[0m", securitySetting.chargerMode);
                payload[index++] = chargerModelen;      
                payload[index++] = securitySetting.chargerMode;

                //Send the payload
                rc = os_mbuf_append(ctxt->om, payload, index);
                return rc == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
            }
            
            //Write can be implemented here
            if (ctxt->op == BLE_GATT_ACCESS_OP_WRITE_CHR)
            {
                //Handle updates (SET commands based on your first byte inside ctxt->om->om_data)
                if (ctxt->om->om_len < 1)
                    return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
                
                uint8_t status = 0x00;                  //Default to failure
                uint8_t cmd = ctxt->om->om_data[0];

                switch(cmd)
                {
                    case SET_SECURITY_SETTING:                             // SET First Time
                    {
                        int index1 = 1;
                        if (ctxt->om->om_len >= 2)
                        {
                            //Receive Offline pin
                            uint8_t offline_pin_len = ctxt->om->om_data[index1++];
                            if (offline_pin_len < 1){
                                ESP_LOGE(SECURITY_TAG,"Received Offline Pin Length CASE FAILED");
                                goto security_failure;
                            }
                            ESP_LOGI(SECURITY_TAG, "Parsed offline_pin_len = %d", offline_pin_len);
                            memcpy(securitySetting.offline_pin, &ctxt->om->om_data[index1], offline_pin_len);
                            securitySetting.offline_pin[offline_pin_len] = '\0';
                            ESP_LOGI(SECURITY_TAG, "\033[95mOffline Pin is %s\033[0m", securitySetting.offline_pin);
                            index1 += offline_pin_len;

                            //FTU Mode
                            uint8_t ftu_mode_len = ctxt->om->om_data[index1++];
                            if (ftu_mode_len != 1){ 
                                ESP_LOGE(SECURITY_TAG,"FTU Mode Length CASE FAILED");
                                goto security_failure;
                            }
                            ESP_LOGI(SECURITY_TAG, "Parsed ftu_mode_len = %d", ftu_mode_len);
                            securitySetting.ftuMode = ctxt->om->om_data[index1++];
                            ESP_LOGI(SECURITY_TAG, "\033[95msecuritySetting.ftu_mode %d\033[0m", securitySetting.ftuMode);

                            //Authentication Flag would be set to 1 if FTU Mode is enabled
                            if (securitySetting.ftuMode == ENABLED) {
                                connectorConfiguration.authenticationFlag = 1; // Enable authentication
                                //save_config_to_nvs();
                                ESP_LOGI(SECURITY_TAG, "Authentication enabled for conn_handle=%d", conn_handle);
                            }
                            else if (securitySetting.ftuMode == DISABLED)
                            {
                                connectorConfiguration.authenticationFlag = 0; // Disable authentication
                                //ESP_LOGE("AUTH_DEBUG", "In SERVICES authontication flag is zero\n");
                                //save_config_to_nvs();
                                ESP_LOGI(SECURITY_TAG, "Authentication Disabled for conn_handle=%d", conn_handle);
                            }

                            //Charger Mode 
                            uint8_t charger_mode_len = ctxt->om->om_data[index1++];
                            if (charger_mode_len != 1){ 
                                ESP_LOGE(SECURITY_TAG,"Charger Mode Length CASE FAILED");
                                goto security_failure;
                            }
                            ESP_LOGI(SECURITY_TAG, "Parsed charger_mode_len = %d", charger_mode_len);
                            securitySetting.chargerMode = ctxt->om->om_data[index1++];
                            ESP_LOGI(SECURITY_TAG, "\033[95msecuritySetting.chargerMode %d\033[0m", securitySetting.chargerMode);
                            
                            save_security_setting_to_nvs();
                            resetReceived = true;
                            
                            send_security_setting_notification(conn_handle, notify_security_setting_handle, SET_SECURITY_SETTING, 1);
                            break;

                        security_failure:
                            send_security_setting_notification(conn_handle, notify_security_setting_handle, SET_SECURITY_SETTING, 0);
                            break;
                        }
                        else {
                            send_security_setting_notification(conn_handle, notify_security_setting_handle, SET_SECURITY_SETTING, 0);
                        }
                        break;
                    } 
                }
            }
            break;
        }
        
        case RFID_SETTING_CHR:
        {

            //Read is being Implemented here
            if (ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR) {

                fetch_rfid_from_nvs();
                uint8_t payload[128];   // adjust size if your tags can be bigger
                int index = 0;
                
                // --- RFID1 ---
                uint8_t rfid1_len = strlen((char*)rfid_data.rfid_tag_nvs[0]);   // or store actual len when you save
                payload[index++] = rfid1_len;
                memcpy(&payload[index], rfid_data.rfid_tag_nvs[0], rfid1_len);
                index += rfid1_len;

                // --- RFID2 ---
                uint8_t rfid2_len = strlen((char*)rfid_data.rfid_tag_nvs[1]);
                payload[index++] = rfid2_len;
                memcpy(&payload[index], rfid_data.rfid_tag_nvs[1], rfid2_len);
                index += rfid2_len;

                // Append to BLE response buffer
                int rc = os_mbuf_append(ctxt->om, payload, index);
                return rc == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
            }
            if (ctxt->op == BLE_GATT_ACCESS_OP_WRITE_CHR)
            {
                //Handle updates (SET commands based on your first byte inside ctxt->om->om_data)
                if (ctxt->om->om_len < 1)
                    return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
                
                uint8_t status = 0x00;                  //Default to failure
                uint8_t cmd = ctxt->om->om_data[0];

                switch(cmd)
                {
                    case RFID_SET:                             // SET First Time
                    {
                        int index1 = 1;
                        if (ctxt->om->om_len >= 2)
                        {
                            //Receive RFID pin
                            uint8_t rfidNo_len = ctxt->om->om_data[index1++];
                            if (rfidNo_len < 1){
                                ESP_LOGE(RFID_TAG,"Received RFID CASE FAILED");
                                goto rfid_failure;
                            }
                            rfid_data.rfidNo = ctxt->om->om_data[index1++];
                            ESP_LOGI(RFID_TAG, "Parsed rfidNo %d", rfid_data.rfidNo);
                            index1++;

                            if(rfid_data.rfidNo == 1)
                                rfidTagConfiguration1ON = true;
                            else if(rfid_data.rfidNo == 2)
                                rfidTagConfiguration2ON = true;

                            break;

                        rfid_failure:
                            send_rfid_setting_notification(rfid_data.rfid_tag[0],conn_handle, notify_rfid_setting_handle, RFID_SET, 0,rfid_data.rfidNo);
                            break;
                        }
                        else {
                            send_rfid_setting_notification(rfid_data.rfid_tag[0],conn_handle, notify_rfid_setting_handle, RFID_SET, 0,rfid_data.rfidNo);
                        }
                        break;
                    } 

                    case RFID_SAVE: 
                    {
                        int index = 1; // Start parsing from 2nd byte (after command ID)
                        if (ctxt->om->om_len < 4) { 
                            ESP_LOGE("RFID", "Invalid SAVE_RFID packet");
                            send_rfid_nvs_notification(conn_handle, notify_rfid_setting_handle, RFID_SAVE, 0);
                            break;
                        }

                        // Step 1: Parse RFID number length (but you actually only expect 0x01 always)
                        uint8_t rfidNo_len = ctxt->om->om_data[index++];
                        if (rfidNo_len != 1) {
                            ESP_LOGE("RFID", "Invalid RFID number length = %d", rfidNo_len);
                            send_rfid_nvs_notification(conn_handle, notify_rfid_setting_handle, RFID_SAVE, 0);
                            break;
                        }

                        // Step 2: Parse RFID number
                        uint8_t rfidNo = ctxt->om->om_data[index++];
                        ESP_LOGI("RFID", "Saving RFID No: %d", rfidNo);

                        // Step 3: Parse RFID1 length + value
                        uint8_t rfid1_len = ctxt->om->om_data[index++];
                        if (rfid1_len > sizeof(rfid_data.rfid_tag[0])) rfid1_len = sizeof(rfid_data.rfid_tag[0]);

                        memcpy(rfid_data.rfid_tag[0], &ctxt->om->om_data[index], rfid1_len);
                        rfid_data.rfid_tag[0][rfid1_len] = '\0'; // null terminate if string
                        index += rfid1_len;

                        // Step 4: Parse RFID2 length + value
                        if (index < ctxt->om->om_len) {
                            uint8_t rfid2_len = ctxt->om->om_data[index++];
                            if (rfid2_len > sizeof(rfid_data.rfid_tag[1])) rfid2_len = sizeof(rfid_data.rfid_tag[1]);

                            memcpy(rfid_data.rfid_tag[1], &ctxt->om->om_data[index], rfid2_len);
                            rfid_data.rfid_tag[1][rfid2_len] = '\0'; // null terminate if string
                            index += rfid2_len;
                        }
                        // uint8_t saved;
                        // saved = save_rfid_to_nvs();
                        // if (saved) {
                        //     ESP_LOGI("APP", "RFID save success");
                        //     send_rfid_nvs_notification(conn_handle, notify_rfid_setting_handle, RFID_SAVE,1);
                        // } else {
                        //     ESP_LOGE("APP", "RFID save failed");
                        //     send_rfid_nvs_notification(conn_handle, notify_rfid_setting_handle, RFID_SAVE,0);
                        // }
                        break;
                    }
                }
            }
            break;
        }

        case LIMIT_SETTING_CHR:
        {
            if (ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR)
            {
                load_limit_setting_from_nvs();
                uint8_t index = 0;
                // Log reading
                ESP_LOGI("Limit_Settings", "Reading LIMIT_SETTING_CHR for conn_handle=%d", conn_handle);

                //Number of Connectors 
                uint8_t num_connector_len = 1;
                ESP_LOGI("Limit_Settings", "Reading Number of Connectors: %d", firstTimeConfigData.num_connector);
                payload[index++] = num_connector_len;
                payload[index++] = firstTimeConfigData.num_connector;
                
                //Limit - Gun A Current
                uint8_t gunACurrent_len = strlen(limitConfigData.gunACurrent);
                ESP_LOGI("Limit_Settings", "Reading Gun A Current: %s (len=%d)", limitConfigData.gunACurrent, gunACurrent_len);
                payload[index++] = gunACurrent_len;
                memcpy(&payload[index], limitConfigData.gunACurrent, gunACurrent_len);
                index += gunACurrent_len;

                //Limit - Gun A Power
                uint8_t gunAPower_len = strlen(limitConfigData.gunAPower);
                ESP_LOGI("Limit_Settings", "Reading Gun A Power: %s (len=%d)", limitConfigData.gunAPower, gunAPower_len);
                payload[index++] = gunAPower_len;
                memcpy(&payload[index], limitConfigData.gunAPower, gunAPower_len);
                index += gunAPower_len;

                //Limit - Gun B Current
                uint8_t gunBCurrent_len = strlen(limitConfigData.gunBCurrent);
                ESP_LOGI("Limit_Settings", "Reading Gun B Current: %s (len=%d)", limitConfigData.gunBCurrent, gunBCurrent_len);
                payload[index++] = gunBCurrent_len;
                memcpy(&payload[index], limitConfigData.gunBCurrent, gunBCurrent_len);
                index += gunBCurrent_len;

                //Limit - Gun B Power
                uint8_t gunBPower_len = strlen(limitConfigData.gunBPower);
                ESP_LOGI("Limit_Settings", "Reading Gun B Power: %s (len=%d)", limitConfigData.gunBPower, gunBPower_len);
                payload[index++] = gunBPower_len;
                memcpy(&payload[index], limitConfigData.gunBPower, gunBPower_len);
                index += gunBPower_len;

                // 🔥 Send the payload
                rc = os_mbuf_append(ctxt->om, payload, index);
                return rc == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
            }
            else if(ctxt->op == BLE_GATT_ACCESS_OP_WRITE_CHR)
            {
                if (ctxt->om->om_len < 1)
                {
                    return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;  // Indicate that this is invalid case and returns
                }
                uint8_t cmd = ctxt->om->om_data[0];
                switch (cmd)
                {                    
                case SET_LIMITS:
                    if (ctxt->om->om_len >= 1)
                        {  
                        uint8_t* data = ctxt->om->om_data;
                        int index = 1;

                        uint8_t Gun_A_current_length = data[index++];
                        memcpy(limitConfigData.gunACurrent, &data[index], Gun_A_current_length);
                        limitConfigData.gunACurrent[Gun_A_current_length] = '\0';  // Null-terminate the string
                        ESP_LOGI("Limit-Tag", "Writing Gun_A_current Limit = %s", limitConfigData.gunACurrent);
                        index += Gun_A_current_length;

                        // Gun B Current
                        uint8_t Gun_B_current_length = data[index++];
                        memcpy(limitConfigData.gunBCurrent, &data[index], Gun_B_current_length);
                        limitConfigData.gunBCurrent[Gun_B_current_length] = '\0';  // Null-terminate the string
                        ESP_LOGI("Limit-Tag", "Writing gunBCurrent Limit = %s", limitConfigData.gunBCurrent);
                        
                        save_limit_setting_to_nvs();
                        send_config_status_notification(conn_handle, notify_limit_Setting_handle, SET_LIMITS, 1);
                    }else {
                        send_config_status_notification(conn_handle, notify_limit_Setting_handle, SET_LIMITS, 0);
                    }
                    break;  

                case SET_POWER_LIMIT:
                    if (ctxt->om->om_len >= 1)
                    {  
                        uint8_t* data = ctxt->om->om_data;
                        int index = 1;

                        uint8_t Gun_A_power_length = data[index++];
                        memcpy(limitConfigData.gunAPower, &data[index], Gun_A_power_length);
                        limitConfigData.gunAPower[Gun_A_power_length] = '\0';  // Null-terminate the string
                        ESP_LOGI("Limit-Tag", "Writing gunAPower Limit = %s", limitConfigData.gunAPower);
                        index += Gun_A_power_length;

                        // Gun B Current
                        uint8_t Gun_B_power_length = data[index++];
                        memcpy(limitConfigData.gunBPower, &data[index], Gun_B_power_length);
                        limitConfigData.gunBPower[Gun_B_power_length] = '\0';  // Null-terminate the string
                        ESP_LOGI("Limit-Tag", "Writing gunBPower Limit = %s", limitConfigData.gunBPower);

                        save_limit_setting_to_nvs();
                        send_config_status_notification(conn_handle, notify_limit_Setting_handle, SET_POWER_LIMIT, 1);
                    }else {
                        send_config_status_notification(conn_handle, notify_limit_Setting_handle, SET_POWER_LIMIT, 0);
                    }
                    break;

                default:
                    return BLE_ATT_ERR_REQ_NOT_SUPPORTED;
                }
                return 0;
            }
            break;
        }

        case LLC_DATA_CHR : 
        {
            if (ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR)
            {
                uint8_t index = 0;
                // Log reading
                ESP_LOGI(LLC_TAG, "Reading LLC_DATA_CHR for conn_handle=%d", conn_handle);
                
                char str[10];                       //Enough for typical float representation
                snprintf(str, sizeof(str), "%.2f", Data_Sensed_LLC_Core0.phaseA_voltage);            
                payload[index++] = strlen(str);    // Length of the string
                ESP_LOGI(LLC_TAG, "PhaseA Voltage: %s", str);
                memcpy(&payload[index], str, strlen(str));
                index += payload[index - 1];

                snprintf(str, sizeof(str), "%.2f", Data_Sensed_LLC_Core0.phaseB_voltage);    
                payload[index++] = strlen(str);        // Length of the string
                ESP_LOGI(LLC_TAG, "PhaseB Voltage: %s", str);
                memcpy(&payload[index], str, strlen(str));
                index += payload[index - 1];

                snprintf(str, sizeof(str), "%.2f", Data_Sensed_LLC_Core0.phaseC_voltage);    
                payload[index++] = strlen(str);        // Length of the string
                ESP_LOGI(LLC_TAG, "PhaseC Voltage: %s", str);
                memcpy(&payload[index], str, strlen(str));
                index += payload[index - 1];

                snprintf(str, sizeof(str), "%.2f", Data_Sensed_LLC_Core0.phaseA_current);    
                payload[index++] = strlen(str);        // Length of the string
                ESP_LOGI(LLC_TAG, "PhaseA Current: %s", str);
                memcpy(&payload[index], str, strlen(str));
                index += payload[index - 1];

                snprintf(str, sizeof(str), "%.2f", Data_Sensed_LLC_Core0.phaseB_current);    
                payload[index++] = strlen(str);        // Length of the string
                 ESP_LOGI(LLC_TAG, "PhaseB Current: %s", str);
                memcpy(&payload[index], str, strlen(str));
                index += payload[index - 1];

                snprintf(str, sizeof(str), "%.2f", Data_Sensed_LLC_Core0.phaseC_current);    
                payload[index++] = strlen(str);        // Length of the string
                 ESP_LOGI(LLC_TAG, "PhaseC Current: %s", str);
                memcpy(&payload[index], str, strlen(str));
                index += payload[index - 1];

                snprintf(str, sizeof(str), "%d", Data_Sensed_LLC_Core0.temperature);    
                payload[index++] = strlen(str);        // Length of the string
                ESP_LOGI(LLC_TAG, "Temperature: %s", str);
                memcpy(&payload[index], str, strlen(str));
                index += payload[index - 1];

                snprintf(str, sizeof(str), "%.2f",sessionWh);
                payload[index++] = strlen(str);        
                ESP_LOGI(LLC_TAG, "Session Wh: %s", str);              
                memcpy(&payload[index], str, strlen(str));
                index += payload[index - 1];
        
                snprintf(str, sizeof(str), "%.2f", Data_Sensed_LLC_Core0.instantaneous_power);
                payload[index++] = strlen(str);        
                ESP_LOGI(LLC_TAG, "Instantaneous Power: %s", str);         
                memcpy(&payload[index], str, strlen(str));
                index += payload[index - 1]; 

                uint8_t cp_len = 1;
                ESP_LOGI(AC_CHARGE_TAG, "CP State: %d",Data_Sensed_LLC_Core0.cp_state);
                payload[index++] = cp_len;
                payload[index++] = Data_Sensed_LLC_Core0.cp_state;

                snprintf(str, sizeof(str), "%.2f", Data_Sensed_LLC_Core0.rcmu);
                payload[index++] = strlen(str);            
                ESP_LOGI(LLC_TAG, "RCMU: %s", str);     
                memcpy(&payload[index], str, strlen(str));
                index += payload[index - 1];

                snprintf(str, sizeof(str), "%.2f", Data_Sensed_LLC_Core0.ne_voltage);
                payload[index++] = strlen(str);           
                ESP_LOGI(LLC_TAG, "NE Voltage: %s", str);      
                memcpy(&payload[index], str, strlen(str));
                index += payload[index - 1];

                uint8_t gun_per_phase_current_len = 1;
                ESP_LOGI(AC_CHARGE_TAG, "Gun per phase Current: %d",connectorConfiguration.gun_per_phase_current);
                payload[index++] = gun_per_phase_current_len;
                payload[index++] = connectorConfiguration.gun_per_phase_current;

                snprintf(str, sizeof(str), "%.2f", grid_max_current);
                payload[index++] = strlen(str);           
                ESP_LOGI(LLC_TAG, "grid_max_current: %s", str);      
                memcpy(&payload[index], str, strlen(str));
                index += payload[index - 1];

                // 🔥 Send the payload
                rc = os_mbuf_append(ctxt->om, payload, index);
                return rc == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
            }
            break;
        }

        case AC_CHARGE_CON_CHR : 
        {
            if (ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR)
            {
                uint8_t index = 0;
                // Log reading
                ESP_LOGI(AC_CHARGE_TAG, "Reading AC_CHARGE_CON_CHR for conn_handle=%d", conn_handle);
                
                //Sending the Authentication Status - Auth 
                uint8_t auth_len = 1;
                ESP_LOGI(AC_CHARGE_TAG, "Auth Status: %d",auth);
                payload[index++] = auth_len;
                payload[index++] = auth;

                //Sending the Fault Status - fault 
                uint8_t fault_len = 1;
                ESP_LOGI(AC_CHARGE_TAG, "Fault Status: %d",fault);
                payload[index++] = fault_len;
                payload[index++] = fault;

                //Sending the Fault Reason - Fault Reason 
                uint8_t fault_reason_len = 1;
                ESP_LOGI(AC_CHARGE_TAG, "Fault Reason: %d",fault);
                payload[index++] = fault_reason_len;
                payload[index++] = faultReason;

                //Sending the Avalible Status - Available 
                uint8_t avail_len = 1;
                ESP_LOGI(AC_CHARGE_TAG, "availablility Status: %d",available);
                payload[index++] = avail_len;
                payload[index++] = available;

                //Sending the New Status
                uint8_t new_status_len = 1;
                ESP_LOGI(AC_CHARGE_TAG, "New Status: %d",new_status);
                payload[index++] = new_status_len;
                payload[index++] = new_status;

                //Sending the Prev Status
                uint8_t prev_status_len = 1;
                ESP_LOGI(AC_CHARGE_TAG, "Prev Status: %d",prev_status);
                payload[index++] = prev_status_len;
                payload[index++] = prev_status;

                //Sending the Battery Voltage
                char str[10];                       //Enough for typical float representation
                snprintf(str, sizeof(str), "%.2f", batteryVoltageAvg);            
                payload[index++] = strlen(str);    // Length of the string
                memcpy(&payload[index], str, strlen(str));
                index += payload[index - 1];

                //Tariff Length
                uint8_t tariff_len = strlen(connectionConfiguration.tariff_str);
                ESP_LOGI(AC_CHARGE_TAG, "Tariff: %s (len=%d)", connectionConfiguration.tariff_str, tariff_len);
                payload[index++] = tariff_len; 
                memcpy(&payload[index], connectionConfiguration.tariff_str, tariff_len);
                index += tariff_len;

                //PMU Status
                uint8_t pmu_status_len = 1;
                ESP_LOGI(AC_CHARGE_TAG, "pmu_status_len:%d", pmuStatusFlag);
                payload[index++] = pmu_status_len; 
                payload[index++] = pmuStatusFlag;

                // --- RFID1 ---
                fetch_rfid_from_nvs();
                uint8_t rfid1_len = strlen((char*)rfid_data.rfid_tag_nvs[0]);   // or store actual len when you save
                payload[index++] = rfid1_len;
                memcpy(&payload[index], rfid_data.rfid_tag_nvs[0], rfid1_len);
                index += rfid1_len;

                // --- RFID2 ---
                uint8_t rfid2_len = strlen((char*)rfid_data.rfid_tag_nvs[1]);
                payload[index++] = rfid2_len;
                memcpy(&payload[index], rfid_data.rfid_tag_nvs[1], rfid2_len);
                index += rfid2_len;

                //---- AC charge controller Firmware -----
                uint8_t ac_char_Con_firmware = strlen(FIRMWARE_VERSION);
                payload[index++] = ac_char_Con_firmware;
                memcpy(&payload[index], FIRMWARE_VERSION, ac_char_Con_firmware);
                index += ac_char_Con_firmware;

                //AC Charge Controller Internet Status 
                uint8_t ac_char_Con_internet_len = 1;
                payload[index++] = ac_char_Con_internet_len;
                payload[index++] = connectedToSSID;
                
                //AC Charge Controller Google Ping Status 
                uint8_t ac_char_Con_googlePin_len = 1;
                payload[index++] = ac_char_Con_googlePin_len;
                payload[index++] = googlePingFine;

                //Ocpp Status
                uint8_t ocpp_version_len = strlen(ocpp_data.version);
                ESP_LOGI("Connect_Config_TAG", "OCPP Version: %s (len=%d)", ocpp_data.version, ocpp_version_len);
                payload[index++] = ocpp_version_len; 
                memcpy(&payload[index], ocpp_data.version, ocpp_version_len);
                index += ocpp_version_len;

                uint8_t ocppwebsocketConnection_len = 1;
                ESP_LOGI("Connect_Config_TAG", "websocketConnection %d", ocpp_data.ocppWebsocketConnected);
                payload[index++] = ocppwebsocketConnection_len; 
                payload[index++] = ocpp_data.ocppWebsocketConnected; 

                uint8_t ocppInternetConnection_len = 1;
                ESP_LOGI("Connect_Config_TAG", "ocppInternetConnection %d", ocpp_data.ocppInternetConnected);
                payload[index++] = ocppInternetConnection_len; 
                payload[index++] = ocpp_data.ocppInternetConnected; 

                uint8_t bootNotification_len = 1;
                ESP_LOGI("Connect_Config_TAG", "Boot Notification %d", ocpp_data.bootNotificationReceived);
                payload[index++] = bootNotification_len; 
                payload[index++] = ocpp_data.bootNotificationReceived; 

                // 🔥 Send the payload
                rc = os_mbuf_append(ctxt->om, payload, index);
                return rc == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
            }
            break;
        }
        
        default:
            break;
    }
        return 0;
}

//New Wifi Service 
int wifi_svr(uint16_t conn_handle, uint16_t attr_handle,struct ble_gatt_access_ctxt *ctxt, void *arg){
    uint16_t uuid16;
    int rc;
    uint8_t payload[185] = {0};

    uuid16 = extract_uuid16_from_thrpt_uuid128(ctxt->chr->uuid);
    assert(uuid16 != 0);

    (void)attr_handle;
    (void)arg;

    s_conn_handle = conn_handle;  // remember central

    switch (uuid16) 
    {
        case DATA_EXCHANGE_CHR:

            if (ctxt->op == BLE_GATT_ACCESS_OP_WRITE_CHR) {
                ESP_LOGI("Wifi", "Entered at Write CHR");

                if (ctxt->om->om_data[0] == START_SCAN_DATA_FRAME) {        // 0x01
                    ESP_LOGI("Wifi", "Entered at Start SCAN");
                    listAccessPoints = true;               // Wi-Fi task will scan
                    return 0;
                }

                else if (ctxt->om->om_data[0] == CONNECT_AP_DATA_FRAME)     // 0x02: [0x02, ssid_index]
                {                                                       
                    ESP_LOGI("Received","CONNECT_AP");
                    uint8_t idx = ctxt->om->om_data[1];         //Getting the SSID Number 
                    ESP_LOGI(BLE_TAG,"SSIDNO : %d", idx);

                    //Error Handling 
                    if (numberOfAccessPoints == 0 ||
                        idx >= (uint8_t)numberOfAccessPoints ||
                        idx >= WIFI_SSID_LIST_MAX) {
                        indicate_cmd_error(CONNECT_AP_DATA_FRAME);
                        return 0;
                    }

                    // Remember target SSID (by value) and stage globals
                    strncpy(s_req_ssid, ssidList[idx-1], sizeof(s_req_ssid) - 1);
                    s_req_ssid[sizeof(s_req_ssid) - 1] = '\0';
                    
                    strncpy(SSID, s_req_ssid, sizeof(SSID) - 1);
                    SSID[strlen(SSID)] = '\0';

                    return 0;
                }

                else if (ctxt->om->om_data[0] == CONNECTION_STATUS_DATA_FRAME) { // 0x05
                    ESP_LOGI("Received","CONNECTION_STATUS_DATA_FRAME");
                    indicate_status_min();
                    return 0;
                }

                else if (ctxt->om->om_data[0] ==PASSWORD_DATA_FRAME) {          // 0x03: [0x03, pass_bytes...]
                    ESP_LOGI("Received","PASSWORD_DATA_FRAME");

                    // uint8_t buf[1 + WIFI_PASS_MAX_LEN];
                    // int n = ble_hs_mbuf_to_flat(ctxt->om, buf, sizeof buf, NULL);
                    // if (n <= 1) {
                    //     indicate_cmd_error(PASSWORD_DATA_FRAME);
                    //     return 0; // empty not allowed
                    // }
                    // if (s_req_ssid[0] == '\0') {
                    //     indicate_cmd_error(PASSWORD_DATA_FRAME);
                    //     return 0; // no prior 0x02
                    // }
                    // int pwlen = n - 1; // rest is password
                    // if (pwlen > WIFI_PASS_MAX_LEN) {
                    //     pwlen = WIFI_PASS_MAX_LEN;
                    // }
                    
                    uint16_t pwlen = ctxt->om->om_len - 1;
                    //Copy the password from byte index 1 onwards
                    memcpy(Password, &ctxt->om->om_data[1], pwlen);
                    Password[pwlen] = '\0';
                    ESP_LOGI(BLE_TAG, "Complete password received (%u bytes): %s", pwlen, Password);

                    // Trigger the change now (WiFi task will handle connect/fallback/persist)
                    changeAccessPoint = true;
                    s_have_pending_connect = true;
                    s_conn_poll_attempts   = 0;
                    esp_timer_stop(s_conn_poll_timer);  // safe even if not running
                    ESP_ERROR_CHECK(esp_timer_start_periodic(
                        s_conn_poll_timer,
                        CONN_POLL_PERIOD_MS * 1000));
                    return 0;
                }

                return 0; // other commands will come later
            } // END WRITE_CHR

            if (ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR) {
                ESP_LOGI("Read Operation", "SSID");
                testCounter++;
                ESP_LOGI("Read Operation", "TestCounter %d",testCounter);

                if (ssid_index >= numberOfAccessPoints) {
                    // No more SSIDs left
                    ESP_LOGE("Read Operation", "Error Thrown");
                    return BLE_ATT_ERR_ATTR_NOT_FOUND;
                }

                //const char *ssid = ssidList[ssid_index];
                //size_t len = strlen(ssid);

                rc = os_mbuf_append(ctxt->om, ssidList[ssid_index], sizeof(ssidList[ssid_index])); // +1 to include '\0'

                if (rc == 0) {
                    ssid_index++;  // only move to next if successfully appended
                    return 0;      // success
                } else {
                    return BLE_ATT_ERR_INSUFFICIENT_RES;
                }
                return 0;
            }
        
        return 0;
        //break;

        default:
            assert(0);
            return BLE_ATT_ERR_UNLIKELY;
    } // END switch
}

//Charging Session Service
int charging_session_svr(uint16_t conn_handle, uint16_t attr_handle, struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    uint16_t uuid16;
    int rc;
    uint8_t payload[185] = {0};
    uuid16 = extract_uuid16_from_thrpt_uuid128(ctxt->chr->uuid);
    assert(uuid16 != 0);

    switch (uuid16)
    {
        case CHARGING_CHR:
        {
            if (ctxt->op == BLE_GATT_ACCESS_OP_WRITE_CHR)
            {
                 if (ctxt->om->om_len < 1)
                {
                    return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;  // Indicate that this is invalid case and returns
                }
                uint8_t cmd = ctxt->om->om_data[0];
                switch (cmd)
                {
                    case START_CHARGING:
                    {
                        uint8_t connectorId_len = ctxt->om->om_data[1]; //It would always be 1 byte 
                        if(connectorId_len == 0){
                            ESP_LOGE(CHARGE_TAG, "Invalid connectorId_len: %d", connectorId_len);
                            return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
                        }
                        chargingSessionData.connectorId = ctxt->om->om_data[2];
                        ESP_LOGI(CHARGE_TAG, "\033[0;36mReceived START_CHARGING command for connectorId: %d\033[0m", chargingSessionData.connectorId);
                        ESP_LOGI(CHARGE_TAG,"\033[0;36mInside the Services the New Status is %d\033[0m",new_status);
                        
                        ocpp_data.ocppConnectorId = chargingSessionData.connectorId;

                        if(chargingSessionData.connectorId == 1 && (new_status == AVAILABLE || new_status == PREPARING)){
                            ESP_LOGI(CHARGE_TAG,"\033[0;Entered the case of Connector Id 1\033[0m");
                            send_charging_session_notification_start_charging(conn_handle, notify_charging_session_handle, START_CHARGING, 1);
                        }
                        // else if(chargingSessionData.connectorId == 2 && (new_status == AVAILABLE || new_status == PREPARING)){
                        //     ESP_LOGI(CHARGE_TAG,"Entered the case of Connector Id 2");
                        //     send_charging_session_notification_start_charging(conn_handle, notify_charging_session_handle, START_CHARGING, 1);
                        // }
                        else 
                            send_charging_session_notification_start_charging(conn_handle, notify_charging_session_handle, START_CHARGING, 0);
                        
                        break;
                    }

                    case CHARGING_PIN:
                    {
                        uint8_t pinLen = ctxt->om->om_data[1];
                        ESP_LOGI(CHARGE_TAG, "\033[0;36Length of Pin Value = %d\033[0m", pinLen);
                        memcpy(chargingSessionData.pinValue, &ctxt->om->om_data[2], pinLen);
                        chargingSessionData.pinValue[pinLen] = '\0';                        // Null-terminate the string
                        ESP_LOGI(CHARGE_TAG, "\033[0;36m Received Pin Value %s\033[0m", chargingSessionData.pinValue);
                        //Compare the Pin Value & inform the App via Notification
                        if(securitySetting.chargerMode == OFFLINE)
                        {
                            offlinePinReceived = true;
                            strncpy(offlinePinFromUser, chargingSessionData.pinValue, sizeof(offlinePinFromUser) - 1);
                            offlinePinFromUser[sizeof(offlinePinFromUser) - 1] = '\0';  //Offline Pin
                            ESP_LOGI(CHARGE_TAG, "\033[0;36m Offline Pin Value in Offline Variable %s\033[0m", offlinePinFromUser);
                        }
                        else if(securitySetting.chargerMode == ONLINE){
                            //Send this to OCPP Controller
                            bleInitiated = true;
                            memcpy(ocpp_data.onlineIdTag,chargingSessionData.pinValue,sizeof(chargingSessionData.pinValue));
                            ESP_LOGI(CHARGE_TAG, "\033[0;36m Online Pin Value in OCPP Variable %s\033[0m", ocpp_data.onlineIdTag);
                            data.authorize = FORM_MSG;
                        }
                        break;
                    }
                    
                    case STOP_CHARGING:
                    {
                        ESP_LOGI(CHARGE_TAG, "\033[0;33mReceived STOP_CHARGING command\033[0m");
                        chargingSessionData.stopConnectorId = ctxt->om->om_data[1];
                        ESP_LOGI(CHARGE_TAG,"\033[0;33m Start Charging at Connector %d\033[0m",chargingSessionData.connectorId);
                        ESP_LOGI(CHARGE_TAG,"\033[0;33m Stop Charging at Connector %d\033[0m",chargingSessionData.stopConnectorId);
                        if(chargingSessionData.stopConnectorId == 1 || chargingSessionData.stopConnectorId == 2){
                            ESP_LOGI(CHARGE_TAG,"\033[0;33m Inside the Stop Charging if case\033[0m");
                            ReceivedStopFromBLE = true;
                        }
                        else 
                            send_charging_session_notification_stop_charging(conn_handle, notify_charging_session_handle, STOP_CHARGING, 0);
                        break;
                    }
                    
                    default:
                        return BLE_ATT_ERR_REQ_NOT_SUPPORTED;
                }
                return 0;
            }
            break;
        }

        default:
            break;
    }
    
    return 0;
} 
