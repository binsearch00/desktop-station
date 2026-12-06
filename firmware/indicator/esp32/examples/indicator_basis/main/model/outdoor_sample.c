#include "outdoor_sample.h"

#include <string.h>

// BLE 广播可包含多个字段。只解析匹配室外节点 UUID 的 Service Data，字段表见节点 README。
enum {
    SERVICE_DATA_128 = 0x21,
    SAMPLE_V1_SIZE = 7,
    SAMPLE_V2_SIZE = 9,
    SAMPLE_V3_SIZE = 10,
    SAMPLE_V4_SIZE = 12,
    BATTERY_BARS_BASE = 0x80,
};
static const uint8_t service_uuid[] = {
    0x85, 0x91, 0xe3, 0x51, 0x73, 0x99, 0x08, 0x8b,
    0xb4, 0x46, 0x3d, 0xb9, 0x91, 0x9d, 0x5e, 0xe0,
};

static uint16_t read_le16(const uint8_t *bytes)
{
    return (uint16_t)bytes[0] | ((uint16_t)bytes[1] << 8);
}

static void decode_power(struct outdoor_sample *sample, uint8_t level, uint8_t power)
{
    if (level <= 100) {
        sample->battery_level = OUTDOOR_BATTERY_PERCENT;
        sample->battery_value = level;
    } else if (level >= BATTERY_BARS_BASE && level <= BATTERY_BARS_BASE + 4) {
        sample->battery_level = OUTDOOR_BATTERY_BARS;
        sample->battery_value = level - BATTERY_BARS_BASE;
    }
    if (power <= OUTDOOR_NOT_CHARGING) {
        sample->power_status = (enum outdoor_power_status)power;
    }
}

// 两字节依次容纳年份偏移、月份和日期。无效日期只影响 About，温湿度样本仍可使用。
static void decode_build_date(struct outdoor_firmware_version *firmware, uint16_t packed)
{
    static const uint8_t days_in_month[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    unsigned year = 2000 + (packed >> 9);
    unsigned month = (packed >> 5) & 0x0f;
    unsigned day = packed & 0x1f;
    if (month == 0 || month > 12 || day == 0) {
        return;
    }
    bool leap_day = month == 2 && year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
    if (day <= (unsigned)days_in_month[month - 1] + leap_day) {
        firmware->build_year = year;
        firmware->build_month = month;
        firmware->build_day = day;
    }
}

bool outdoor_sample_decode(const uint8_t *advertisement, size_t size, struct outdoor_sample *sample)
{
    // V1 只有读数，V2 增加供电，V3 和 V4 依次增加固件版本与日期。长度必须符合相应版本。
    static const uint8_t version_sizes[] = {
        0, SAMPLE_V1_SIZE, SAMPLE_V2_SIZE, SAMPLE_V3_SIZE, SAMPLE_V4_SIZE,
    };
    const size_t sample_offset = 1 + sizeof(service_uuid);
    while (size > 0) {
        size_t length = *advertisement++;
        if (length == 0 || length >= size) {
            return false;
        }
        if (length > sample_offset && advertisement[0] == SERVICE_DATA_128 &&
            memcmp(advertisement + 1, service_uuid, sizeof(service_uuid)) == 0) {
            const uint8_t *data = advertisement + sample_offset;
            uint8_t protocol = data[0];
            if (protocol == 0 || protocol >= sizeof(version_sizes) ||
                length - sample_offset != version_sizes[protocol]) {
                return false;
            }
            uint16_t encoded_temp = read_le16(data + 3);
            int32_t temp = encoded_temp <= INT16_MAX ? encoded_temp : (int32_t)encoded_temp - 65536;
            uint16_t humidity = read_le16(data + 5);
            if (temp < -4000 || temp > 12500 || humidity > 10000) {
                return false;
            }
            *sample = (struct outdoor_sample){
                .sequence = read_le16(data + 1),
                .temperature_centi_c = temp,
                .humidity_centi_rh = humidity,
            };
            if (protocol == 2) {
                decode_power(sample, data[7], data[8]);
            } else if (protocol >= 3) {
                // V3 起电源状态只占低三位，剩下五位与下一个字节拼出固件版本。
                decode_power(sample, data[7], data[8] & 0x07);
                uint16_t version = ((uint16_t)(data[8] >> 3) << 8) | data[9];
                sample->firmware = (struct outdoor_firmware_version){
                    .available = true,
                    .major = version >> 10,
                    .minor = (version >> 6) & 0x0f,
                    .patch = (version >> 1) & 0x1f,
                    .development = (version & 1) != 0,
                };
                if (protocol == 4) {
                    decode_build_date(&sample->firmware, read_le16(data + 10));
                }
            }
            return true;
        }
        advertisement += length;
        size -= length + 1;
    }
    return false;
}

bool outdoor_sample_is_fresh(const struct outdoor_sample *sample, int64_t now_us)
{
    return sample->received_us > 0 && now_us - sample->received_us < 30000000;
}
