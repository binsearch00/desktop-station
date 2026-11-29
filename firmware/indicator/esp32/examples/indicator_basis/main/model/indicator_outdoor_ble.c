#include "outdoor_sample.h"
#include "view_data.h"

#include <string.h>
#include "esp_timer.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"

static const char *TAG = "outdoor_ble";
static struct outdoor_sample last_sample;
static ble_addr_t source_address;
static int64_t last_log_us;

static void start_scan(void);

static int on_gap_event(struct ble_gap_event *event, void *arg)
{
    if (event->type == BLE_GAP_EVENT_DISC_COMPLETE) {
        start_scan();
        return 0;
    }
    if (event->type != BLE_GAP_EVENT_DISC) {
        return 0;
    }

    const struct ble_gap_disc_desc *report = &event->disc;
    struct outdoor_sample sample;
    if (!outdoor_sample_decode(report->data, report->length_data, &sample)) {
        return 0;
    }

    int64_t now = esp_timer_get_time();
    bool same_source = last_sample.received_us != 0 &&
                       source_address.type == report->addr.type &&
                       memcmp(source_address.val, report->addr.val, sizeof(source_address.val)) == 0;
    bool fresh = outdoor_sample_is_fresh(&last_sample, now);
    if ((same_source && sample.sequence == last_sample.sequence) || (!same_source && fresh)) {
        return 0;
    }

    sample.received_us = now;
    if (esp_event_post_to(view_event_handle, VIEW_EVENT_BASE, VIEW_EVENT_OUTDOOR_SAMPLE,
                          &sample, sizeof(sample), 0) != ESP_OK) {
        return 0;
    }
    source_address = report->addr;
    last_sample = sample;
    if (!fresh || now - last_log_us >= 60000000) {
        ESP_LOGI(TAG, "Outdoor seq=%u temp_centi_c=%d humidity_centi_rh=%u",
                 (unsigned)sample.sequence, (int)sample.temperature_centi_c, (unsigned)sample.humidity_centi_rh);
        last_log_us = now;
    }
    return 0;
}

static void start_scan(void)
{
    uint8_t address_type;
    int result = ble_hs_util_ensure_addr(0);
    if (result == 0) {
        result = ble_hs_id_infer_auto(0, &address_type);
    }
    if (result == 0) {
        const struct ble_gap_disc_params params = {
            .itvl = 160,
            .window = 80,
            .passive = 1,
        };
        result = ble_gap_disc(address_type, BLE_HS_FOREVER, &params, on_gap_event, NULL);
    }
    if (result != 0) {
        ESP_LOGW(TAG, "Passive scan unavailable: %d", result);
    } else {
        ESP_LOGI(TAG, "Passive outdoor scan started");
    }
}

static void run_ble(void *argument)
{
    nimble_port_run();
    nimble_port_freertos_deinit();
}

void indicator_outdoor_ble_init(void)
{
    esp_err_t result = nimble_port_init();
    if (result != ESP_OK) {
        ESP_LOGW(TAG, "BLE initialization failed: %s", esp_err_to_name(result));
        return;
    }
    ble_hs_cfg.sync_cb = start_scan;
    nimble_port_freertos_init(run_ble);
}
