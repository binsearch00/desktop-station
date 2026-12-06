#include "outdoor_sample.h"
#include "view_data.h"
#include "mac_address.h"

#include <string.h>
#include "esp_timer.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"

// D1S 被动监听 XIAO 的 BLE 广播。温湿度、供电和固件信息通过同一个样本事件交给界面。
static const char *TAG = "outdoor_ble";
static struct outdoor_sample last_sample;
static ble_addr_t source_address;
static uint8_t configured_address[MAC_ADDRESS_BYTES];
static bool address_configured;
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
    // 有配置时只收指定地址。没有配置时，第一次成功上报的节点在本次开机内一直保留。
    if ((address_configured && memcmp(configured_address, report->addr.val, sizeof(configured_address))) ||
        (last_sample.received_us && ble_addr_cmp(&source_address, &report->addr) != 0)) {
        return 0;
    }
    struct outdoor_sample sample;
    if (!outdoor_sample_decode(report->data, report->length_data, &sample)) {
        return 0;
    }

    int64_t now = esp_timer_get_time();
    bool fresh = outdoor_sample_is_fresh(&last_sample, now);
    // XIAO 会多次广播同一次采样。重复包不刷新年龄，避免旧读数一直显示在线。
    if (last_sample.received_us && sample.sequence == last_sample.sequence) {
        return 0;
    }

    sample.received_us = now;
    // 蓝牙回调不能等待界面队列。若入队失败，后续重复包仍有机会补送本次样本。
    if (esp_event_post_to(view_event_handle, VIEW_EVENT_BASE, VIEW_EVENT_OUTDOOR_SAMPLE,
                          &sample, sizeof(sample), 0) != ESP_OK) {
        return 0;
    }
    if (!last_sample.received_us) {
        source_address = report->addr;
        const uint8_t *address = source_address.val;
        ESP_LOGI(TAG, "Outdoor node %02X:%02X:%02X:%02X:%02X:%02X (%s)",
                 address[5], address[4], address[3], address[2], address[1], address[0],
                 address_configured ? "configured" : "selected for this boot");
    }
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
    const char *setting = CONFIG_STATION_OUTDOOR_BLE_ADDRESS;
    if (*setting) {
        uint8_t address[MAC_ADDRESS_BYTES];
        if (!parse_mac_address(setting, address)) {
            ESP_LOGW(TAG, "Invalid CONFIG_STATION_OUTDOOR_BLE_ADDRESS; outdoor scan disabled");
            return;
        }
        // 菜单与串口日志按常用顺序写 MAC，NimBLE 的地址字节顺序与之相反。
        for (size_t i = 0; i < sizeof(address); ++i) {
            configured_address[i] = address[sizeof(address) - 1 - i];
        }
        address_configured = true;
    }
    esp_err_t result = nimble_port_init();
    if (result != ESP_OK) {
        ESP_LOGW(TAG, "BLE initialization failed: %s", esp_err_to_name(result));
        return;
    }
    ble_hs_cfg.sync_cb = start_scan;
    nimble_port_freertos_init(run_ble);
}
