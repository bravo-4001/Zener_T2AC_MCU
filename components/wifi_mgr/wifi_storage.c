#include "wifi_storage.h"
#include "wifi_task.h"     // for WIFI_*_MAX_LEN
#include <string.h>
#include "nvs_flash.h"
#include "nvs.h"

#define WIFI_NS     "wifi_mgr"
#define KEY_CUR_SSID  "cur_ssid"
#define KEY_CUR_PASS  "cur_pass"
#define KEY_PREV_SSID "prev_ssid"
#define KEY_PREV_PASS "prev_pass"

static bool nvs_get_str_(nvs_handle_t h, const char *key, char *out, size_t out_sz) {
    size_t need = 0;
    esp_err_t e = nvs_get_str(h, key, NULL, &need);
    if (e != ESP_OK || need == 0 || need > out_sz) return false;
    return (nvs_get_str(h, key, out, &need) == ESP_OK);
}

static bool nvs_set_str_(nvs_handle_t h, const char *key, const char *val) {
    return (nvs_set_str(h, key, val ? val : "") == ESP_OK);
}

bool wifi_storage_load_current(char *ssid_out, char *pass_out) {
    nvs_handle_t h;
    if (nvs_open(WIFI_NS, NVS_READONLY, &h) != ESP_OK) return false;

    bool ok1 = ssid_out && nvs_get_str_(h, KEY_CUR_SSID, ssid_out, WIFI_SSID_MAX_LEN + 1);
    bool ok2 = pass_out && nvs_get_str_(h, KEY_CUR_PASS, pass_out, WIFI_PASS_MAX_LEN + 1);
    nvs_close(h);
    return ok1 && ok2;
}

bool wifi_storage_save_current(const char *ssid, const char *pass) {
    nvs_handle_t h;
    if (nvs_open(WIFI_NS, NVS_READWRITE, &h) != ESP_OK) return false;

    bool ok = nvs_set_str_(h, KEY_CUR_SSID, ssid) &&
              nvs_set_str_(h, KEY_CUR_PASS, pass) &&
              (nvs_commit(h) == ESP_OK);
    nvs_close(h);
    return ok;
}

bool wifi_storage_load_previous(char *ssid_out, char *pass_out) {
    nvs_handle_t h;
    if (nvs_open(WIFI_NS, NVS_READONLY, &h) != ESP_OK) return false;

    bool ok1 = ssid_out && nvs_get_str_(h, KEY_PREV_SSID, ssid_out, WIFI_SSID_MAX_LEN + 1);
    bool ok2 = pass_out && nvs_get_str_(h, KEY_PREV_PASS, pass_out, WIFI_PASS_MAX_LEN + 1);
    nvs_close(h);
    return ok1 && ok2;
}

bool wifi_storage_save_previous(const char *ssid, const char *pass) {
    nvs_handle_t h;
    if (nvs_open(WIFI_NS, NVS_READWRITE, &h) != ESP_OK) return false;

    bool ok = nvs_set_str_(h, KEY_PREV_SSID, ssid) &&
              nvs_set_str_(h, KEY_PREV_PASS, pass) &&
              (nvs_commit(h) == ESP_OK);
    nvs_close(h);
    return ok;
}
