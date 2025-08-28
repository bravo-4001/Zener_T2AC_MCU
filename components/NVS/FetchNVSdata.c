#include "../../main/main.h"

static const char *FETCH_NVS = "Fetch_NVS";
#define WIFI_NAMESPACE "wifi_creds"

/**
 * Fetch Wi-Fi credentials from NVS
 */
esp_err_t load_wifi_credentials_nvs(char *ssid, size_t ssid_size, char *password, size_t pass_size) {
    nvs_handle_t nvs_handle;
    esp_err_t err;

    err = nvs_open(WIFI_NAMESPACE, NVS_READONLY, &nvs_handle);
    if (err != ESP_OK) {
        ESP_LOGE(FETCH_NVS, "Error opening NVS handle: %s", esp_err_to_name(err));
        return err;
    }

    err = nvs_get_str(nvs_handle, "ssid", ssid, &ssid_size);
    if (err != ESP_OK) {
        ESP_LOGE(FETCH_NVS, "Failed to get SSID: %s", esp_err_to_name(err));
        nvs_close(nvs_handle);
        return err;
    }

    err = nvs_get_str(nvs_handle, "password", password, &pass_size);
    if (err != ESP_OK) {
        ESP_LOGE(FETCH_NVS, "Failed to get password: %s", esp_err_to_name(err));
        nvs_close(nvs_handle);
        return err;
    }

    ESP_LOGI(FETCH_NVS, "Fetched SSID: %s", ssid);
    ESP_LOGI(FETCH_NVS, "Fetched Password: %s", password);

    nvs_close(nvs_handle);
    return ESP_OK;
}

void load_first_time_config_from_nvs(void) {
    nvs_handle_t nvs_handle;
    esp_err_t err = nvs_open("FTC", NVS_READONLY, &nvs_handle);
    if (err != ESP_OK) {
        ESP_LOGE(FETCH_NVS, "Failed to open NVS: %s", esp_err_to_name(err));
        return;
    }

    // Read the flag first
    err = nvs_get_i8(nvs_handle, "firstFlag", (int8_t *)&firstTimeConfigData.ftcSettingFlagDone);
    if (err != ESP_OK) {
        ESP_LOGW(FETCH_NVS, "Flag not found, using defaults");
        nvs_close(nvs_handle);
        return;   // Nothing more to read
    }

    // If flag is not set (not 1), then skip reading other fields
    if (firstTimeConfigData.ftcSettingFlagDone != 1) {
        ESP_LOGI(FETCH_NVS, "First-time config flag not set. Using defaults.");
        nvs_close(nvs_handle);
        return;
    }

    // --- If flag == 1, then load other values ---
    nvs_get_i8(nvs_handle, "firstNumConn",  (int8_t *)&firstTimeConfigData.num_connector);
    nvs_get_i8(nvs_handle, "firstPhase",    (int8_t *)&firstTimeConfigData.noOfPhases);

    // Strings
    size_t required_size;

    required_size = sizeof(firstTimeConfigData.totalRatedPowerValue);
    nvs_get_str(nvs_handle, "firstTRP", firstTimeConfigData.totalRatedPowerValue, &required_size);

    required_size = sizeof(firstTimeConfigData.serialNumber);
    nvs_get_str(nvs_handle, "firstSeri", firstTimeConfigData.serialNumber, &required_size);

    nvs_close(nvs_handle);
}

void load_security_setting_from_nvs(void) {
    nvs_handle_t nvs_handle;
    esp_err_t err = nvs_open("security", NVS_READONLY, &nvs_handle);
    if (err != ESP_OK) {
        ESP_LOGE("NVS", "Failed to open NVS: %s", esp_err_to_name(err));
        return;
    }

    size_t required_size;

    // Read the offline pin
    required_size = sizeof(securitySetting.offline_pin);
    err = nvs_get_str(nvs_handle, "offline_pin", securitySetting.offline_pin, &required_size);
    if (err == ESP_OK) {
        //ESP_LOGI("NVS", "Offline Pin: %s (len=%d)", securitySetting.offline_pin, strlen(securitySetting.offline_pin));
    } else {
        ESP_LOGE("NVS", "Failed to read offline pin: %s", esp_err_to_name(err));
    }

    //Read the FTU Mode Settings 
    err = nvs_get_u8(nvs_handle, "ftuMode", &securitySetting.ftuMode);
    if (err == ESP_OK) {    
        //ESP_LOGI("NVS", "FTU Mode: %d", securitySetting.ftuMode);
    } else {
        ESP_LOGE("NVS", "Failed to read FTU Mode: %s", esp_err_to_name(err));
    }

    //Read the Charger Mode 
    err = nvs_get_u8(nvs_handle, "chargerMode", &securitySetting.chargerMode);
    if (err == ESP_OK) {    
        //ESP_LOGI("NVS", "chargerMode: %d", securitySetting.chargerMode);
    } else {
        ESP_LOGE("NVS", "Failed to read chargerMode : %s", esp_err_to_name(err));
    }

    /**
     * Offline Mode Configuration (retrieved from NVS):
     * - FTU mode or Authenticated mode
     * - Offline current & power limit per connector (defaults = max)
     * - RFID-A, RFID-B, Offline PIN (defaults = empty/null)
     * - Rated Power
     *
     * Online Mode Configuration (retrieved from NVS):
     * - Internet + OCPP connection establishment
     * - SSID (default empty)
     * - Password (default empty)
     * - connectionURL (default empty)
     * - Host (default empty)
     * - Port Number (default empty)
     * - WebSocket connection type (default empty)
     *
     * These values guide how CAN, MQTT, Wi-Fi, and Charging Logic will initialize.
     */

    if(securitySetting.chargerMode == ONLINE) {
        ESP_LOGI("MODE", "Operating in ONLINE mode");

        if(load_wifi_credentials_nvs(connected_ssid, sizeof(connected_ssid), connected_password, sizeof(connected_password)) == ESP_OK) {
            ESP_LOGI("WiFi", "SSID: %s", connected_ssid);
            ESP_LOGI("WiFi", "Password: %s", connected_password);
        } else {
            ESP_LOGW("WiFi", "No credentials found in NVS");
        }
        
        load_server_settings_from_nvs();

    } 
    else if(securitySetting.chargerMode == OFFLINE) {
        ESP_LOGI("MODE", "Operating in OFFLINE mode");
        if(securitySetting.ftuMode == ENABLED) {
            ESP_LOGI("MODE", "FTU Mode is ENABLED");
        } else {
            ESP_LOGI("MODE", "FTU Mode is DISABLED, Hence we need authentication Mode");
        }
    }

    nvs_close(nvs_handle);
}

void load_server_settings_from_nvs(void)
{
    nvs_handle_t nvs_handle;
    esp_err_t err = nvs_open("server", NVS_READONLY, &nvs_handle);
    if (err != ESP_OK) {
        ESP_LOGE("NVS", "Failed to open NVS: %s", esp_err_to_name(err));
        return;
    }

    size_t required_size;
    
    // Load URL
    required_size = sizeof(connectionConfiguration.url_str);
    err = nvs_get_str(nvs_handle, "url", connectionConfiguration.url_str, &required_size);
    if (err != ESP_OK) {
        ESP_LOGE("NVS", "Failed to read URL: %s", esp_err_to_name(err));
    }

    // Load Host
    required_size = sizeof(connectionConfiguration.host_str);
    err = nvs_get_str(nvs_handle, "host", connectionConfiguration.host_str, &required_size);
    if (err != ESP_OK) {
        ESP_LOGE("NVS", "Failed to read Host: %s", esp_err_to_name(err));
    }

    // Load Port
    required_size = sizeof(connectionConfiguration.port_str);
    err = nvs_get_str(nvs_handle, "port", connectionConfiguration.port_str, &required_size);
    if (err != ESP_OK) {
        ESP_LOGE("NVS", "Failed to read Port: %s", esp_err_to_name(err));
    }

    // Load ocpp_security
    err = nvs_get_u8(nvs_handle, "OcppSecurity", &connectionConfiguration.ocpp_security);
    if (err != ESP_OK) {
        ESP_LOGE("NVS", "Failed to read OcppSecurity: %s", esp_err_to_name(err));
    }

    // Load ocpp_version
    err = nvs_get_u8(nvs_handle, "OcppVersion", &connectionConfiguration.ocpp_version);
    if (err != ESP_OK) {
        ESP_LOGE("NVS", "Failed to read OcppVersion: %s", esp_err_to_name(err));
    }

    // Load Tariff
    required_size = sizeof(connectionConfiguration.tariff_str);
    err = nvs_get_str(nvs_handle, "tariff", connectionConfiguration.tariff_str, &required_size);
    if (err != ESP_OK) {
        ESP_LOGE("NVS", "Failed to read Tariff: %s", esp_err_to_name(err));
    }
    nvs_close(nvs_handle);
}

void load_config_from_nvs(void)
{
    nvs_handle_t nvs_handle;
    esp_err_t err = nvs_open("storage", NVS_READONLY, &nvs_handle);
    if (err != ESP_OK) return;

    //Meter Type 
    nvs_get_u8(nvs_handle, "AuthFlag", &chargerConfiguration.authenticationFlag);
    
    nvs_close(nvs_handle);
}

void load_limit_setting_from_nvs(void)
{
    nvs_handle_t nvs_handle;
    esp_err_t err = nvs_open("limit", NVS_READONLY, &nvs_handle);
    if (err != ESP_OK) {
        ESP_LOGE("NVS", "Failed to open NVS: %s", esp_err_to_name(err));
        return;
    }

    size_t required_size;

    // Load gunACurrent
    required_size = sizeof(limitConfigData.gunACurrent);
    err = nvs_get_str(nvs_handle, "gunACurrent", limitConfigData.gunACurrent, &required_size);
    if (err == ESP_OK) {
        ESP_LOGI("NVS", "gunACurrent: %s (len=%d)", limitConfigData.gunACurrent, strlen(limitConfigData.gunACurrent));
    } else {
        ESP_LOGE("NVS", "Failed to read gunACurrent: %s", esp_err_to_name(err));
    }

    // Load gunBCurrent
    required_size = sizeof(limitConfigData.gunBCurrent);
    err = nvs_get_str(nvs_handle, "gunBCurrent", limitConfigData.gunBCurrent, &required_size);
    if (err == ESP_OK) {
        ESP_LOGI("NVS", "gunBCurrent: %s (len=%d)", limitConfigData.gunBCurrent, strlen(limitConfigData.gunBCurrent));
    } else {
        ESP_LOGE("NVS", "Failed to read gunBCurrent: %s", esp_err_to_name(err));
    }
    // required_size = sizeof(limitConfigData.onlineLimits.chargerPower);
    // nvs_get_str(nvs_handle, "online_chargerPower", limitConfigData.onlineLimits.chargerPower, &required_size);
    // required_size = sizeof(limitConfigData.offlineLimits.chargerPower);
    // nvs_get_str(nvs_handle, "offline_chargerPower", limitConfigData.offlineLimits.chargerPower, &required_size);
    // required_size = sizeof(limitConfigData.onlineLimits.gunAPower);
    // nvs_get_str(nvs_handle, "online_gunAPower", limitConfigData.onlineLimits.gunAPower, &required_size);
    required_size = sizeof(limitConfigData.gunACurrent);

    err = nvs_get_str(nvs_handle, "gunACurrent", limitConfigData.gunACurrent, &required_size);
    if (err != ESP_OK) {
        ESP_LOGE(FETCH_NVS, "Failed to read gunACurrent: %s", esp_err_to_name(err));
    } else {
        ESP_LOGI(FETCH_NVS, "gunACurrent: %s", limitConfigData.gunACurrent);
    }

    // required_size = sizeof(limitConfigData.offlineLimits.gunAPower);
    // nvs_get_str(nvs_handle, "offline_gunAPower", limitConfigData.offlineLimits.gunAPower, &required_size);
    // required_size = sizeof(limitConfigData.offlineLimits.gunACurrent);
    // nvs_get_str(nvs_handle, "offline_gunACurrent", limitConfigData.offlineLimits.gunACurrent, &required_size);
    // required_size = sizeof(limitConfigData.onlineLimits.gunBPower);
    // nvs_get_str(nvs_handle, "online_gunBPower", limitConfigData.onlineLimits.gunBPower, &required_size);
    required_size = sizeof(limitConfigData.gunBCurrent);
    nvs_get_str(nvs_handle, "gunBCurrent", limitConfigData.gunBCurrent, &required_size);
    // required_size = sizeof(limitConfigData.offlineLimits.gunBPower);
    // nvs_get_str(nvs_handle, "offline_gunBPower", limitConfigData.offlineLimits.gunBPower, &required_size);
    // required_size = sizeof(limitConfigData.offlineLimits.gunBCurrent);
    // nvs_get_str(nvs_handle, "offline_gunBCurrent", limitConfigData.offlineLimits.gunBCurrent, &required_size);

    nvs_close(nvs_handle);
}

void fetch_rfid_from_nvs(void) {
    nvs_handle_t handle;
    esp_err_t err;

    // Open NVS
    err = nvs_open(RFID_NAMESPACE, NVS_READONLY, &handle);
    if (err != ESP_OK) {
        ESP_LOGE("RFID", "Error opening NVS handle for read: %s", esp_err_to_name(err));
        return;
    }

    // --- RFID Tag 0 ---
    size_t required_size = sizeof(rfid_data.rfid_tag[0]);
    err = nvs_get_str(handle, "rfid_tag0", (char*)rfid_data.rfid_tag[0], &required_size);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        ESP_LOGW("RFID", "No RFID tag0 found in NVS");
        rfid_data.rfid_tag[0][0] = '\0'; // empty string
    } else if (err != ESP_OK) {
        ESP_LOGE("RFID", "Failed to fetch tag0: %s", esp_err_to_name(err));
        rfid_data.rfid_tag[0][0] = '\0';
    } else {
        ESP_LOGI("RFID", "Loaded RFID tag0: %s", rfid_data.rfid_tag[0]);
    }

    // --- RFID Tag 1 ---
    required_size = sizeof(rfid_data.rfid_tag[1]);
    err = nvs_get_str(handle, "rfid_tag1", (char*)rfid_data.rfid_tag[1], &required_size);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        ESP_LOGW("RFID", "No RFID tag1 found in NVS");
        rfid_data.rfid_tag[1][0] = '\0';
    } else if (err != ESP_OK) {
        ESP_LOGE("RFID", "Failed to fetch tag1: %s", esp_err_to_name(err));
        rfid_data.rfid_tag[1][0] = '\0';
    } else {
        ESP_LOGI("RFID", "Loaded RFID tag1: %s", rfid_data.rfid_tag[1]);
    }

    nvs_close(handle);
}
