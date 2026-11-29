#include "outdoor_sample.h"

#include <string.h>

enum { SERVICE_DATA_128 = 0x21, SAMPLE_SIZE = 7 };
static const uint8_t service_uuid[] = {
    0x85, 0x91, 0xe3, 0x51, 0x73, 0x99, 0x08, 0x8b,
    0xb4, 0x46, 0x3d, 0xb9, 0x91, 0x9d, 0x5e, 0xe0,
};

static uint16_t read_le16(const uint8_t *bytes)
{
    return (uint16_t)bytes[0] | ((uint16_t)bytes[1] << 8);
}

bool outdoor_sample_decode(const uint8_t *advertisement, size_t size, struct outdoor_sample *sample)
{
    while (size > 0) {
        size_t length = *advertisement++;
        if (length == 0 || length >= size) {
            return false;
        }
        if (length == 1 + sizeof(service_uuid) + SAMPLE_SIZE &&
            advertisement[0] == SERVICE_DATA_128 &&
            memcmp(advertisement + 1, service_uuid, sizeof(service_uuid)) == 0) {
            const uint8_t *data = advertisement + 1 + sizeof(service_uuid);
            uint16_t encoded_temp = read_le16(data + 3);
            int32_t temp = encoded_temp <= INT16_MAX ? encoded_temp : (int32_t)encoded_temp - 65536;
            uint16_t humidity = read_le16(data + 5);
            if (data[0] != 1 || temp < -4000 || temp > 12500 || humidity > 10000) {
                return false;
            }
            *sample = (struct outdoor_sample){
                .sequence = read_le16(data + 1),
                .temperature_centi_c = temp,
                .humidity_centi_rh = humidity,
            };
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
