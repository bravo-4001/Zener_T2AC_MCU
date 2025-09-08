#include "../../main/main.h"
#include "../wifi_mgr/wifi_task.h"

#define CONN_POLL_PERIOD_MS    2000   // poll every 2s
#define CONN_POLL_MAX_ATTEMPTS 8      // ~16s window

extern uint8_t s_next_read_idx  ;   // which SSID to return on next READ
extern uint8_t s_reads_remaining;   // decremented each successful READ
extern char s_req_ssid[WIFI_SSID_MAX_LEN + 1];
extern bool s_have_pending_connect;
extern esp_timer_handle_t s_conn_poll_timer;
extern uint16_t s_conn_handle;
extern int  s_conn_poll_attempts;


//Added by Dhruv
extern uint8_t notification_state ;
extern bool notify_wifi_state ;
extern bool notify_indicate_enabled ;

extern int wifi_svr(uint16_t conn_handle, uint16_t attr_handle, struct ble_gatt_access_ctxt *ctxt, void *arg);
extern int restricted_access_svr(uint16_t conn_handle, uint16_t attr_handle, struct ble_gatt_access_ctxt *ctxt, void *arg);
extern int charging_session_svr(uint16_t conn_handle, uint16_t attr_handle, struct ble_gatt_access_ctxt *ctxt, void *arg);
extern void indicate_scan_count(uint8_t count);
extern void indicate_status_min(void);
extern void indicate_cmd_error(uint8_t cmd);
extern void conn_poll_timer_cb(void *arg);
extern void send_rfid_setting_notification(char* str_rfid, uint16_t conn_handle, uint16_t chr_val_handle, uint8_t command_id, uint8_t status,uint8_t noOfRfid);
extern void send_charging_session_notification_other(uint16_t conn_handle, uint16_t chr_val_handle, uint8_t command_id, uint8_t status);
extern void send_data_notification(uint16_t conn_handle, uint16_t attr_handle, uint8_t *data, uint16_t length);
extern void send_charging_session_notification_stop_charging(uint16_t conn_handle, uint16_t chr_val_handle, uint8_t command_id, uint8_t status);