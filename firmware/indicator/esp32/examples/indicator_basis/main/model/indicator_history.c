#include "indicator_history.h"

#include "esp_timer.h"
#include "indicator_storage.h"
#include "nvs.h"
#include <math.h>
#include <time.h>

// 这是历史数据的设备接口。environment_history.c 管理时间槽和快照结构，本文件负责并发和存储。
#define HISTORY_KEY "env-trend-v2"
#define LEGACY_HISTORY_KEY "env-trend-v1"
#define CHECKPOINT_INTERVAL_US (10LL * 60 * 1000000)

static const char *TAG = "env-history";
static portMUX_TYPE history_lock = portMUX_INITIALIZER_UNLOCKED;
static struct environment_history history;
static struct environment_history_snapshot saved;
static uint32_t history_revision;

// Restore and checkpoint both run on app_main. The UI never touches this buffer or performs Flash I/O.
static struct environment_history_snapshot staging;

static bool load_snapshot(char *key)
{
    size_t length = sizeof(staging);
    esp_err_t result = indicator_storage_read(key, &staging, &length);
    if (result == ESP_ERR_NVS_NOT_FOUND) {
        return false;
    }
    if (result != ESP_OK || !environment_history_decode_snapshot(&staging, length)) {
        ESP_LOGW(TAG, "History snapshot ignored: %s", result == ESP_OK ? "invalid format" : esp_err_to_name(result));
        return false;
    }
    return true;
}

void indicator_history_restore(void)
{
    if (!load_snapshot(HISTORY_KEY) && !load_snapshot(LEGACY_HISTORY_KEY)) {
        return;
    }
    portENTER_CRITICAL(&history_lock);
    saved = staging;
    portEXIT_CRITICAL(&history_lock);
    ESP_LOGI(TAG, "History snapshot loaded; wall clock required to align it");
}

void indicator_history_record_indoor(const struct indoor_sample *sample)
{
    enum environment_history_series series;
    int16_t value;
    switch (sample->type) {
    case SENSOR_DATA_TEMP:
        series = HISTORY_INDOOR_TEMP;
        value = lroundf(sample->value * 10);
        break;
    case SENSOR_DATA_HUMIDITY:
        series = HISTORY_INDOOR_HUMIDITY;
        value = lroundf(sample->value * 10);
        break;
    case SENSOR_DATA_CO2:
        series = HISTORY_CO2;
        value = lroundf(sample->value / HISTORY_CO2_PPM_PER_COUNT);
        break;
    case SENSOR_DATA_TVOC:
        if (indoor_sample_state(sample, sample->received_us) != INDOOR_LIVE) {
            return;
        }
        series = HISTORY_VOC;
        value = sample->value;
        break;
    default:
        return;
    }
    portENTER_CRITICAL(&history_lock);
    environment_history_record(&history, series, sample->received_us, value);
    ++history_revision;
    portEXIT_CRITICAL(&history_lock);
}

void indicator_history_record_outdoor(const struct outdoor_sample *sample)
{
    int16_t temperature = lroundf(sample->temperature_centi_c / 10.0f);
    int16_t humidity = lroundf(sample->humidity_centi_rh / 10.0f);
    portENTER_CRITICAL(&history_lock);
    environment_history_record(&history, HISTORY_OUTDOOR_TEMP, sample->received_us, temperature);
    environment_history_record(&history, HISTORY_OUTDOOR_HUMIDITY, sample->received_us, humidity);
    ++history_revision;
    portEXIT_CRITICAL(&history_lock);
}

void indicator_history_read(enum environment_history_series series, int64_t now_us, int64_t epoch,
                            int16_t values[ENVIRONMENT_HISTORY_MINUTES])
{
    portENTER_CRITICAL(&history_lock);
    environment_history_read(&history, &saved, series, now_us, epoch, values);
    portEXIT_CRITICAL(&history_lock);
}

void indicator_history_checkpoint(void)
{
    static int64_t attempted_us;
    static uint32_t committed_revision;
    int64_t now_us = esp_timer_get_time();
    if (now_us - attempted_us < CHECKPOINT_INTERVAL_US) {
        return;
    }

    // 先在锁内生成一份一致的快照。写 Flash 时释放锁，让新样本可以继续进来。
    int64_t epoch = time(NULL);
    portENTER_CRITICAL(&history_lock);
    uint32_t snapshot_revision = history_revision;
    bool ready = snapshot_revision != committed_revision &&
                 environment_history_make_snapshot(&history, &saved, now_us, epoch, &staging);
    portEXIT_CRITICAL(&history_lock);
    if (!ready) {
        return;
    }

    attempted_us = now_us;
    esp_err_t result = indicator_storage_write(HISTORY_KEY, &staging, sizeof(staging));
    if (result != ESP_OK) {
        ESP_LOGW(TAG, "History snapshot write failed: %s", esp_err_to_name(result));
        return;
    }
    portENTER_CRITICAL(&history_lock);
    saved = staging;
    portEXIT_CRITICAL(&history_lock);
    // 只把本次快照对应的序号记为已保存，写入期间到达的新样本会留到下次。
    committed_revision = snapshot_revision;
    ESP_LOGI(TAG, "History snapshot saved");
}
