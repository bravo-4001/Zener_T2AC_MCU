#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    WIFI_STATE_BOOT_UP = 0,
    WIFI_STATE_STEADY ,
    WIFI_STATE_CHANGING ,
    WIFI_STATE_SCANNING 
} wifi_state_e;

/* Optional helper (gets const string for logs) */
const char* wifi_state_to_str(wifi_state_e s);

#ifdef __cplusplus
}
#endif
