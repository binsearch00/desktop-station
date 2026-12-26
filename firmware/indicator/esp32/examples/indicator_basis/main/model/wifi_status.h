#pragma once
#include "wifi_recovery.h"

struct view_data_wifi_st
{
    enum station_phase phase;
    char ssid[33];
    int8_t rssi;
    char ip[16];
    char gateway[16];
    unsigned retry_seconds;
};
