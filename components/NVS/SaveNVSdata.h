#include "../../main/main.h"
#include "../ocppUartComm/ocppUart.h"

#define RFID_NAMESPACE "rfid_data"

extern void save_firstTimeConfig_to_nvs(void);
extern void save_security_setting_to_nvs(void);
extern void save_server_settings_to_nvs(void);
extern void save_config_to_nvs(void);
extern int save_rfid_to_nvs(int index);
extern void save_limit_setting_to_nvs(void);
extern esp_err_t save_wifi_credentials_nvs(const char *ssid, const char *password);
extern esp_err_t save_session_energy_to_nvs(float energy_kWh);

