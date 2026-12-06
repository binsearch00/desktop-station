#include "indoor_sensor.h"
#include "cobs.h"

#include <math.h>
#include <string.h>

// 这一层只认原厂串口协议，不访问 UART 或界面，便于在电脑上单独验证解析。
#define INDOOR_STALE_US (30LL * 1000000)

// These are the original RP2040 wire IDs. B3/B4 carry the Grove AHT20 readings.
enum indoor_packet_type {
    PACKET_CO2 = 0xb2,
    PACKET_TEMPERATURE = 0xb3,
    PACKET_HUMIDITY = 0xb4,
    PACKET_VOC_INDEX = 0xb5,
};

// 帧内第一个字节标识传感器，后四个字节按小端序保存一个 32 位浮点值。
static bool decode_sample(const uint8_t *packet, struct indoor_sample *sample)
{
    _Static_assert(sizeof(float) == 4, "RP2040 samples use binary32");
    uint32_t bits = (uint32_t)packet[1] | (uint32_t)packet[2] << 8 |
                    (uint32_t)packet[3] << 16 | (uint32_t)packet[4] << 24;
    float value;
    memcpy(&value, &bits, sizeof(value));
    if (!isfinite(value)) {
        return false;
    }

    static const float ranges[SENSOR_DATA_COUNT][2] = {
        [SENSOR_DATA_CO2] = {1, 40000},
        [SENSOR_DATA_TVOC] = {0, 500},
        [SENSOR_DATA_TEMP] = {-40, 85},
        [SENSOR_DATA_HUMIDITY] = {0, 100},
    };
    enum sensor_data_type type;
    switch (packet[0]) {
        case PACKET_CO2:         type = SENSOR_DATA_CO2; break;
        case PACKET_TEMPERATURE: type = SENSOR_DATA_TEMP; break;
        case PACKET_HUMIDITY:    type = SENSOR_DATA_HUMIDITY; break;
        case PACKET_VOC_INDEX:   type = SENSOR_DATA_TVOC; break;
        default: return false;
    }
    const float *range = ranges[type];
    if (value < range[0] || value > range[1]) {
        return false;
    }
    if ((type == SENSOR_DATA_CO2 || type == SENSOR_DATA_TVOC) && value != (int)value) {
        return false;
    }
    *sample = (struct indoor_sample){.type = type, .value = value};
    return true;
}

// COBS 编码后的帧内不会出现 0。遇到 0 就结束当前帧，也能从超长或损坏的帧重新对齐。
bool indoor_stream_push(struct indoor_stream *stream, uint8_t byte, struct indoor_sample *sample)
{
    if (byte != 0) {
        if (stream->length < sizeof(stream->encoded)) {
            stream->encoded[stream->length++] = byte;
        } else {
            stream->discarding = true;
        }
        return false;
    }

    bool complete = !stream->discarding && stream->length == sizeof(stream->encoded);
    stream->length = 0;
    stream->discarding = false;
    if (!complete) {
        return false;
    }

    uint8_t packet[5];
    cobs_decode_result result = cobs_decode(packet, sizeof(packet),
                                            stream->encoded, sizeof(stream->encoded));
    return result.status == COBS_DECODE_OK && result.out_len == sizeof(packet) &&
           decode_sample(packet, sample);
}

enum indoor_reading_state indoor_sample_state(const struct indoor_sample *sample, int64_t now_us)
{
    if (sample->received_us == 0) {
        return INDOOR_WAITING;
    }
    if (now_us - sample->received_us >= INDOOR_STALE_US) {
        return INDOOR_STALE;
    }
    if (sample->type == SENSOR_DATA_TVOC && sample->value == 0) {
        return INDOOR_WARMING;
    }
    return INDOOR_LIVE;
}
