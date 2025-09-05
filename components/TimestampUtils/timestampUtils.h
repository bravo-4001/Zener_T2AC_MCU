#include <time.h>
#include <sys/time.h>
#include "esp_netif_sntp.h"
#include "esp_log.h"

#define TIME_TAG "Time"

extern uint8_t sync_time(void);
extern char* get_current_timestamp_utc(void); 