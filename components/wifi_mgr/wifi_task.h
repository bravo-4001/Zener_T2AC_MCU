#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "wifi_state.h"

// Sizes / limits
#define WIFI_SSID_MAX_LEN              32
#define WIFI_PASS_MAX_LEN              64
#define WIFI_SSID_LIST_MAX             20

// Timing knobs
#define WIFI_CONNECT_RETRY_PERIOD_MS   10000   // 10 s
#define WIFI_PING_TRIES                3
#define WIFI_PING_TIMEOUT_MS           1000    // 1 s
#define WIFI_PING_FAIL_STREAK_FOR_RECONNECT 3
#define WIFI_SCAN_MAX_DURATION_MS      60000   // 60 s

// Task config (matches your spec)
#define WIFI_TASK_CORE_ID    0
#define WIFI_TASK_PRIORITY   4
#define WIFI_TASK_STACK_WORDS 8192   // ~24 KB bytes (adjust later if you want)

// Working buffer for raw scan records (internal use)
#define WIFI_SCAN_MAX_APS  32

// How often to perform the "internet OK?" check in STEADY state
#define WIFI_PING_PERIOD_MS  5000   // every 5 s
#define CHG_FAIL_MAX_ATTEMPTS  3

_Static_assert(WIFI_SSID_MAX_LEN <= 32, "WIFI_SSID_MAX_LEN must be <= 32 (IDF limit)");
_Static_assert(WIFI_PASS_MAX_LEN <= 64, "WIFI_PASS_MAX_LEN must be <= 64 (IDF limit)");

// Public API
void        wifi_task_init(void);
void        wifi_task_start(void);
void        wifi_task_stop(void);
bool        wifi_is_running(void);
const char* wifi_state_str(void);

extern bool       s_changing_disconnected ;
extern bool            s_scan_started   ;
extern volatile bool   s_scan_done      ;
extern int   s_chg_attempts       ;
extern bool  s_in_fallback        ;


//Added By Dhruv 
// Notification state constants
#define NOT_SET 0
#define SEND_NAP    1
#define SEND_CONNECTION_RESULT    2
#define SEND_CONNECTION_STATUS    3
#define MIN_REQUIRED_MBUF         2

#define NOTIFY_WIFI_CHAR (notification_state >= 1 && notification_state <= 3)
#define NOTIFY (!(((notify_wifi_state || notify_indicate_enabled) && NOTIFY_WIFI_CHAR)))
