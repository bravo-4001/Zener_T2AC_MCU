#pragma once
#include <stdbool.h>
#include "wifi_task.h"  // for buffer sizes and list limits

// Inputs (set externally)
extern char SSID[WIFI_SSID_MAX_LEN + 1];
extern char Password[WIFI_PASS_MAX_LEN + 1];
extern bool listAccessPoints;
extern bool changeAccessPoint;

// Outputs (owned by WiFi task)
extern bool connectedToSSID;
extern bool googlePingFine;
extern int  numberOfAccessPoints;
extern char ssidList[WIFI_SSID_LIST_MAX][WIFI_SSID_MAX_LEN + 1];
