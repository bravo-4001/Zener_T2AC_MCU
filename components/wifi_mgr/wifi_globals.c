#include "wifi_globals.h"

char SSID[WIFI_SSID_MAX_LEN + 1] = {"Zorba"};
char Password[WIFI_PASS_MAX_LEN + 1] = {"1234qwer"};
bool listAccessPoints = false;
bool changeAccessPoint = false;

bool connectedToSSID = false;
bool googlePingFine  = false;
int  numberOfAccessPoints = 0;
char ssidList[WIFI_SSID_LIST_MAX][WIFI_SSID_MAX_LEN + 1] = {{0}};

