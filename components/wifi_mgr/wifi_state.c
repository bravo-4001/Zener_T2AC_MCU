#include "wifi_state.h"

const char* wifi_state_to_str(wifi_state_e s) {
    switch (s) {
        case WIFI_STATE_BOOT_UP:   return "BOOT_UP";
        case WIFI_STATE_STEADY:    return "STEADY_STATE";
        case WIFI_STATE_CHANGING:  return "CHANGING_CONNECTION";
        case WIFI_STATE_SCANNING:  return "WIFI_SCANNING";
        default:                   return "UNKNOWN";
    }
}
