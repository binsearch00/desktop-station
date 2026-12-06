#ifndef STATION_OUTDOOR_SAMPLE_H
#define STATION_OUTDOOR_SAMPLE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum outdoor_battery_level {
    OUTDOOR_BATTERY_UNKNOWN,
    OUTDOOR_BATTERY_PERCENT,
    OUTDOOR_BATTERY_BARS,
};

enum outdoor_power_status {
    OUTDOOR_POWER_UNKNOWN = 0,
    OUTDOOR_USB_PRESENT = 1,
    OUTDOOR_USB_ABSENT = 2,
    OUTDOOR_CHARGING = 3,
    OUTDOOR_NOT_CHARGING = 4,
};

// V1 和 V2 未提供版本，V3 提供版本，V4 再加上日期。build_year 为 0 表示日期缺失。
struct outdoor_firmware_version {
    bool available;
    uint8_t major;
    uint8_t minor;
    uint8_t patch;
    bool development;
    uint16_t build_year;
    uint8_t build_month;
    uint8_t build_day;
};

// 温度和湿度用百分之一单位的整数传输。received_us 是 D1S 自己记录的开机后微秒数。
struct outdoor_sample {
    uint16_t sequence;
    int16_t temperature_centi_c;
    uint16_t humidity_centi_rh;
    int64_t received_us;
    enum outdoor_battery_level battery_level;
    uint8_t battery_value;
    enum outdoor_power_status power_status;
    struct outdoor_firmware_version firmware;
};

bool outdoor_sample_decode(const uint8_t *advertisement, size_t size, struct outdoor_sample *sample);
bool outdoor_sample_is_fresh(const struct outdoor_sample *sample, int64_t now_us);
void indicator_outdoor_ble_init(void);

#endif
