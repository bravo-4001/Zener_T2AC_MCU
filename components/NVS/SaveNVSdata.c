
#include "../../main/main.h"
#include "../ocppUartComm/ocppUart.h"

char *SAVE_TAG = "Save_NVS";
#define WIFI_NAMESPACE "wifi_creds"
#define RFID_NAMESPACE "rfid_data"

/**
 * @brief Save Wi-Fi credentials (SSID and Password) into NVS
 * 
 * @param ssid Wi-Fi SSID string
 * @param password Wi-Fi Password string
 * @return esp_err_t ESP_OK if saved successfully, error code otherwise
 */
esp_err_t save_wifi_credentials_nvs(const char *ssid, const char *password)
{
    nvs_handle_t nvs_handle;
    esp_err_t err;

    // Open NVS storage with read-write mode
    err = nvs_open(WIFI_NAMESPACE, NVS_READWRITE, &nvs_handle);
    if (err != ESP_OK) {
        ESP_LOGE(SAVE_TAG, "Error opening NVS: %s", esp_err_to_name(err));
        return err;
    }

    // Save SSID
    err = nvs_set_str(nvs_handle, "ssid", ssid);
    if (err != ESP_OK) {
        ESP_LOGE(SAVE_TAG, "Failed to write SSID: %s", esp_err_to_name(err));
        nvs_close(nvs_handle);
        return err;
    }

    // Save Password
    err = nvs_set_str(nvs_handle, "password", password);
    if (err != ESP_OK) {
        ESP_LOGE(SAVE_TAG, "Failed to write Password: %s", esp_err_to_name(err));
        nvs_close(nvs_handle);
        return err;
    }

    // Commit changes
    err = nvs_commit(nvs_handle);
    if (err != ESP_OK) {
        ESP_LOGE(SAVE_TAG, "Failed to commit NVS: %s", esp_err_to_name(err));
    } else {
        ESP_LOGI(SAVE_TAG, "Wi-Fi credentials saved successfully (SSID: %s)", ssid);
        ESP_LOGI(SAVE_TAG, "Wi-Fi credentials saved successfully (Password: %s)", password);
    }

    nvs_close(nvs_handle);
    return err;
}

//Function to Save First Time Configuration into NVS 
void save_firstTimeConfig_to_nvs(void)
{
    nvs_handle_t nvs_handle;
    esp_err_t err = nvs_open("FTC", NVS_READWRITE, &nvs_handle);
    if (err != ESP_OK) 
        return;
    
    //First Time Characterstics
    nvs_set_i8(nvs_handle, "firstFlag", firstTimeConfigData.ftcSettingFlagDone);
    nvs_set_str(nvs_handle, "firstTime", firstTimeConfigData.time);
    nvs_set_str(nvs_handle, "firstDate", firstTimeConfigData.date);
    // Save number of connectors
    nvs_set_i8(nvs_handle, "firstNumConn", firstTimeConfigData.num_connector);
    // Save connector types array
    nvs_set_blob(nvs_handle, "firstConnec", firstTimeConfigData.connector_types,firstTimeConfigData.num_connector);
    nvs_set_i8(nvs_handle, "firstPhase", firstTimeConfigData.noOfPhases);
    nvs_set_i8(nvs_handle, "firstPCM", firstTimeConfigData.noOfPCM);
    nvs_set_i8(nvs_handle, "firstDPS", firstTimeConfigData.dynamicPowerSharing);
    nvs_set_i8(nvs_handle, "firstConfM", firstTimeConfigData.configMonth);
    nvs_set_i8(nvs_handle, "firstConfY", firstTimeConfigData.configYear);
    nvs_set_str(nvs_handle, "firstTRP", firstTimeConfigData.totalRatedPowerValue);
    nvs_set_str(nvs_handle, "firstSeri", firstTimeConfigData.serialNumber);

    

    // Commit changes
    err = nvs_commit(nvs_handle);
    if (err != ESP_OK) {
        ESP_LOGE(SAVE_TAG, "Error committing FTC settings to NVS: %s", esp_err_to_name(err));
    }
    else {
        ESP_LOGI(SAVE_TAG, "FTC settings saved successfully");
        ESP_LOGW(SAVE_TAG, "FTC Flag: %d", firstTimeConfigData.ftcSettingFlagDone);
    }
    // Close the NVS handle
    nvs_close(nvs_handle);
    return;
}

// New Functions Created for NVS Security Settings
void save_security_setting_to_nvs(void){
    nvs_handle_t nvs_handle;
    esp_err_t err = nvs_open("security", NVS_READWRITE, &nvs_handle);
    if (err != ESP_OK) return;

    // Save security settings
    nvs_set_str(nvs_handle, "offline_pin", securitySetting.offline_pin);

    nvs_set_u8(nvs_handle, "ftuMode", securitySetting.ftuMode);
    nvs_set_u8(nvs_handle, "chargerMode", securitySetting.chargerMode);

    // Commit changes
    err = nvs_commit(nvs_handle);
    if (err != ESP_OK) {
        ESP_LOGE(SAVE_TAG, "Failed to commit security settings: %s", esp_err_to_name(err));
    }

    nvs_close(nvs_handle);
}

void save_server_settings_to_nvs(void)
{
    nvs_handle_t nvs_handle;
    esp_err_t err = nvs_open("server", NVS_READWRITE, &nvs_handle);
    if (err != ESP_OK) return;

    // Save server settings
    nvs_set_str(nvs_handle, "url", connectionConfiguration.url_str);
    nvs_set_str(nvs_handle, "host", connectionConfiguration.host_str);
    nvs_set_str(nvs_handle, "port", connectionConfiguration.port_str);
    nvs_set_str(nvs_handle, "tariff", connectionConfiguration.tariff_str);
    nvs_set_u8(nvs_handle, "OcppSecurity", connectionConfiguration.ocpp_security);
    nvs_set_u8(nvs_handle, "OcppVersion", connectionConfiguration.ocpp_version);

    // Commit changes
    err = nvs_commit(nvs_handle);
    if (err != ESP_OK) {
        ESP_LOGE(SAVE_TAG, "Error committing server settings to NVS: %s", esp_err_to_name(err));
    }
    else{
        ESP_LOGI(SAVE_TAG, "Saved to the NVS");
    }

    // Close the NVS handle
    nvs_close(nvs_handle);
}

void save_config_to_nvs(void)
{
    nvs_handle_t nvs_handle;
    esp_err_t err = nvs_open("storage", NVS_READWRITE, &nvs_handle);
    if (err != ESP_OK) return;
    
    //Charger Configuration
    nvs_set_u8(nvs_handle, "AuthFlag", connectorConfiguration.authenticationFlag);
    
    nvs_commit(nvs_handle);
    nvs_close(nvs_handle);
}

void save_limit_setting_to_nvs(void)
{
    nvs_handle_t nvs_handle;
    esp_err_t err = nvs_open("limit", NVS_READWRITE, &nvs_handle);
    if (err != ESP_OK) return;

    // Save gunACirrent
    err = nvs_set_str(nvs_handle, "gunACurrent", limitConfigData.gunACurrent);
    if (err != ESP_OK) {
        ESP_LOGE(SAVE_TAG, "Failed to save gunACurrent: %s", esp_err_to_name(err));
    } else {
        ESP_LOGI(SAVE_TAG, "gunACurrent saved successfully");
    }

    // Save gunBCurrent
    err = nvs_set_str(nvs_handle, "gunBCurrent", limitConfigData.gunBCurrent);
    if (err != ESP_OK) {
        ESP_LOGE(SAVE_TAG, "Failed to save gunBCurrent: %s", esp_err_to_name(err));
    } else {
        ESP_LOGI(SAVE_TAG, "gunBCurrent saved successfully");
    }

    // Save gunAPower
    err = nvs_set_str(nvs_handle, "gunAPower", limitConfigData.gunAPower);
    if (err != ESP_OK) {
        ESP_LOGE(SAVE_TAG, "Failed to save gunAPower: %s", esp_err_to_name(err));
    } else {
        ESP_LOGI(SAVE_TAG, "gunAPower saved successfully");
    }

    // Save gunBPower
    err = nvs_set_str(nvs_handle, "gunBPower", limitConfigData.gunBPower);
    if (err != ESP_OK) {
        ESP_LOGE(SAVE_TAG, "Failed to save gunBPower: %s", esp_err_to_name(err));
    } else {
        ESP_LOGI(SAVE_TAG, "gunBPower saved successfully");
    }

    // Commit changes
    err = nvs_commit(nvs_handle);
    if (err != ESP_OK) {
        ESP_LOGE(SAVE_TAG, "Failed to commit limit settings: %s", esp_err_to_name(err));
    }
    nvs_close(nvs_handle);
}

/*
void save_Power_limit_setting_to_nvs(void)
{
    nvs_handle_t nvs_handle;
    esp_err_t err = nvs_open("Power_Setting", NVS_READWRITE, &nvs_handle);
    if (err != ESP_OK) return;

    // Save gunAPower
    err = nvs_set_str(nvs_handle, "gunAPower", limitConfigData.gunAPower);
    if (err != ESP_OK) {
        ESP_LOGE(SAVE_TAG, "Failed to save gunAPower: %s", esp_err_to_name(err));
    } else {
        ESP_LOGI(SAVE_TAG, "gunAPower saved successfully");
    }

    // Save gunBPower
    err = nvs_set_str(nvs_handle, "gunBPower", limitConfigData.gunBPower);
    if (err != ESP_OK) {
        ESP_LOGE(SAVE_TAG, "Failed to save gunBPower: %s", esp_err_to_name(err));
    } else {
        ESP_LOGI(SAVE_TAG, "gunBPower saved successfully");
    }

    // Commit changes
    err = nvs_commit(nvs_handle);
    if (err != ESP_OK) {
        ESP_LOGE(SAVE_TAG, "Failed to commit limit settings: %s", esp_err_to_name(err));
    }
    nvs_close(nvs_handle);
}
*/

//Create A function to Save the RFID Data into NVS
int save_rfid_to_nvs(int index) {
    nvs_handle_t handle;
    esp_err_t err;

    if (index < 0 || index > 1) {
        ESP_LOGE("RFID", "Invalid index: %d", index);
        return 0;
    }

    // Open NVS storage
    err = nvs_open(RFID_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        ESP_LOGE("RFID", "Error opening NVS handle: %s", esp_err_to_name(err));
        return 0;
    }

    // Pick key based on index
    const char *key = (index == 0) ? "rfid_tag0" : "rfid_tag1";

    // Save the specific tag
    err = nvs_set_str(handle, key, rfid_data.rfid_tag[index]);
    if (err != ESP_OK) {
        ESP_LOGE("RFID", "Failed to save %s: %s", key, esp_err_to_name(err));
        nvs_close(handle);
        return 0;
    }

    // Commit to flash
    err = nvs_commit(handle);
    nvs_close(handle);

    if (err != ESP_OK) {
        ESP_LOGE("RFID", "NVS commit failed: %s", esp_err_to_name(err));
        return 0;
    }

    ESP_LOGI("RFID", "RFID tag[%d] saved to NVS", index);
    return 1;
}

esp_err_t save_session_energy_to_nvs(float energy_kWh)
{
    nvs_handle_t nvs_handle;
    esp_err_t err;

    // Convert float -> int (e.g., keep 3 decimal places)
    int32_t energy_scaled = (int32_t)(energy_kWh);

    // Open NVS in read-write mode
    err = nvs_open("sessionWh", NVS_READWRITE, &nvs_handle);
    if (err != ESP_OK) return err;

    // Save float as a blob (since NVS doesn't support float directly)
    err = nvs_set_i32(nvs_handle, "session_energy", energy_scaled);
    if (err == ESP_OK) {
        err = nvs_commit(nvs_handle);  // Commit changes
    }

    nvs_close(nvs_handle);
    return err;
}
