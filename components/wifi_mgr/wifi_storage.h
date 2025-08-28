#pragma once
#include <stdbool.h>

bool wifi_storage_load_current(char *ssid_out, char *pass_out);
bool wifi_storage_save_current(const char *ssid, const char *pass);
bool wifi_storage_load_previous(char *ssid_out, char *pass_out);
bool wifi_storage_save_previous(const char *ssid, const char *pass);

