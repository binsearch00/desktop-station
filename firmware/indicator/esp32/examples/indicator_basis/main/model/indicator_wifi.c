#include "indicator_wifi.h"
#include "esp_event.h"
#include "esp_heap_caps.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

static const char *TAG = "wifi-model";
static esp_netif_t *station;
static SemaphoreHandle_t wake;
static QueueHandle_t commands;
static atomic_bool scan_requested, disconnected, shutting_down;

struct wifi_command {
    int32_t id;
    struct view_data_wifi_config network;
};

// 系统事件只做记录和唤醒。扫描、切网和恢复都交给同一个任务，避免两个任务同时启停驱动。
static void station_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == IP_EVENT) {
        if (id == IP_EVENT_STA_GOT_IP) {
            const ip_event_got_ip_t *event = data;
            if (event->esp_netif != station) return;
            ESP_LOGI(TAG, "got ip:" IPSTR " gateway:" IPSTR,
                     IP2STR(&event->ip_info.ip), IP2STR(&event->ip_info.gw));
        } else if (id == IP_EVENT_STA_LOST_IP) {
            ESP_LOGW(TAG, "IP_EVENT_STA_LOST_IP");
        } else return;
    } else if (id == WIFI_EVENT_STA_CONNECTED) {
        const wifi_event_sta_connected_t *event = data;
        ESP_LOGI(TAG, "WIFI_EVENT_STA_CONNECTED channel=%u", event->channel);
    } else if (id == WIFI_EVENT_STA_DISCONNECTED) {
        const wifi_event_sta_disconnected_t *event = data;
        ESP_LOGW(TAG, "WIFI_EVENT_STA_DISCONNECTED reason=%u", event->reason);
        // 仅在掉线时采样，最多每分钟一次，便于对照驱动警告和片内可用内存。
        static int64_t next_sample_us;
        int64_t now = esp_timer_get_time();
        if (now >= next_sample_us) {
            next_sample_us = now + 60000000LL;
            const uint32_t caps = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
            ESP_LOGI(TAG, "internal heap free=%u largest=%u minimum=%u",
                     (unsigned)heap_caps_get_free_size(caps),
                     (unsigned)heap_caps_get_largest_free_block(caps),
                     (unsigned)heap_caps_get_minimum_free_size(caps));
        }
        atomic_store(&disconnected, true);
    } else if (id == WIFI_EVENT_STA_START) {
        ESP_LOGI(TAG, "WIFI_EVENT_STA_START");
    } else return;
    xSemaphoreGive(wake);
}

static void view_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (id == VIEW_EVENT_SHUTDOWN || id == VIEW_EVENT_FACTORY_RESET) {
        atomic_store(&shutting_down, true);
    } else if (id == VIEW_EVENT_WIFI_LIST_REQ) {
        atomic_store(&scan_requested, true);
    } else {
        struct wifi_command command = { .id = id };
        if (id == VIEW_EVENT_WIFI_CONNECT) command.network = *(struct view_data_wifi_config *)data;
        // 只执行最后一次手动选择。扫描使用单独的标志，不会覆盖连接请求。
        xQueueOverwrite(commands, &command);
    }
    xSemaphoreGive(wake);
}

static void scan_and_publish_wifi_list(void)
{
    wifi_ap_record_t records[WIFI_SCAN_LIST_SIZE];
    struct view_data_wifi_list list = {0};
    uint16_t number = WIFI_SCAN_LIST_SIZE;
    esp_err_t err = esp_wifi_scan_start(NULL, true);
    if (err == ESP_OK) err = esp_wifi_scan_get_ap_records(&number, records);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Wi-Fi scan unavailable: %s", esp_err_to_name(err));
        number = 0;
    } else {
        ESP_LOGI(TAG, "Wi-Fi scan returned %u access points", number);
    }
    for (unsigned i = 0; i < number; ++i) {
        const char *ssid = (const char *)records[i].ssid;
        unsigned j = 0;
        while (j < list.cnt && strcmp(list.aps[j].ssid, ssid) != 0) ++j;
        if (*ssid && j == list.cnt) {
            strlcpy(list.aps[j].ssid, ssid, sizeof(list.aps[j].ssid));
            list.aps[j].rssi = records[i].rssi;
            list.aps[j].auth_mode = records[i].authmode != WIFI_AUTH_OPEN;
            ++list.cnt;
        }
    }
    // 即使扫描失败也要让页面结束等待。这里没有持有 LVGL 锁。
    esp_event_post_to(view_event_handle, VIEW_EVENT_BASE, VIEW_EVENT_WIFI_LIST,
                      &list, sizeof(list), portMAX_DELAY);
}

static bool driver_ok(const char *operation, esp_err_t err)
{
    if (err == ESP_OK) return true;
    ESP_LOGW(TAG, "%s: %s", operation, esp_err_to_name(err));
    return false;
}

static void connect_station(bool restart)
{
    // 重新启动 STA 会让 ESP-IDF 重建 DHCP 会话。自动恢复不调用 restore 或 set_config。
    if (restart) driver_ok("stop", esp_wifi_stop());
    atomic_store(&disconnected, false);
    if (!driver_ok("start", esp_wifi_start()) || !driver_ok("connect", esp_wifi_connect())) {
        atomic_store(&disconnected, true);
    }
}

static void retry_association(void)
{
    // 短暂掉线通常只需重新关联。驱动未启动时才需要额外启动一次。
    esp_err_t err = esp_wifi_connect();
    if (err == ESP_ERR_WIFI_NOT_STARTED) {
        connect_station(false);
    } else if (!driver_ok("reconnect", err)) {
        atomic_store(&disconnected, true);
    }
}

static bool apply_command(const struct wifi_command *command)
{
    driver_ok("stop before change", esp_wifi_stop());
    if (command->id == VIEW_EVENT_WIFI_CFG_DELETE) {
        ESP_LOGI(TAG, "forget requested");
        driver_ok("forget", esp_wifi_restore());
        // 删除后仍需能扫描，但不能再主动连接旧网络。
        driver_ok("station mode", esp_wifi_set_mode(WIFI_MODE_STA));
        driver_ok("scan mode", esp_wifi_start());
        return false;
    }

    const struct view_data_wifi_config *network = &command->network;
    wifi_config_t config = {0};
    // SSID 最长 32 字节，驱动的定长数组恰好容纳满长名称，不要求末尾再加零。
    memcpy(config.sta.ssid, network->ssid, strnlen(network->ssid, sizeof(config.sta.ssid)));
    if (network->have_password) {
        memcpy(config.sta.password, network->password, sizeof(config.sta.password));
        config.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;
    }
    config.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;
    if (!driver_ok("set station", esp_wifi_set_config(WIFI_IF_STA, &config))) {
        driver_ok("scan mode", esp_wifi_start());
        return false;
    }
    ESP_LOGI(TAG, "join requested");
    connect_station(false);
    return true;
}

static void publish_status(const struct wifi_recovery *state, const wifi_ap_record_t *ap,
                           const esp_netif_ip_info_t *info, int64_t now)
{
    static const char *const phases[] = {
        [STATION_UNCONFIGURED] = "unconfigured", [STATION_JOINING] = "joining",
        [STATION_WAIT_IP] = "waiting-for-ip", [STATION_IP_READY] = "ip-ready",
        [STATION_RETRY_WAIT] = "retry-wait",
    };
    static struct view_data_wifi_st previous;
    struct view_data_wifi_st st;
    memset(&st, 0, sizeof(st));
    st.phase = state->phase;
    if (state->phase == STATION_IP_READY || state->phase == STATION_WAIT_IP) {
        strlcpy(st.ssid, (const char *)ap->ssid, sizeof(st.ssid));
        st.rssi = ap->rssi;
    }
    if (state->phase == STATION_IP_READY) {
        snprintf(st.ip, sizeof(st.ip), IPSTR, IP2STR(&info->ip));
        if (info->gw.addr) snprintf(st.gateway, sizeof(st.gateway), IPSTR, IP2STR(&info->gw));
    } else if (state->phase == STATION_WAIT_IP || state->phase == STATION_RETRY_WAIT) {
        st.retry_seconds = wifi_retry_seconds(state, now);
    }
    if (memcmp(&previous, &st, sizeof(st)) == 0) return;
    if (st.phase != previous.phase) {
        ESP_LOGI(TAG, "%s -> %s rssi=%d retry=%us", phases[previous.phase], phases[st.phase],
                 st.rssi, st.retry_seconds);
    }
    // 队列满时下一轮重新发送最新状态，不让界面阻塞网络恢复。
    if (esp_event_post_to(view_event_handle, VIEW_EVENT_BASE, VIEW_EVENT_WIFI_ST,
                          &st, sizeof(st), 0) == ESP_OK) memcpy(&previous, &st, sizeof(st));
}

static void wifi_task(void *arg)
{
    wifi_config_t saved = {0};
    bool configured = esp_wifi_get_config(WIFI_IF_STA, &saved) == ESP_OK && saved.sta.ssid[0];
    struct wifi_recovery state;
    wifi_recovery_reset(&state, configured, esp_timer_get_time());
    if (configured) {
        connect_station(false);
    } else {
        driver_ok("scan mode", esp_wifi_start());
        uint8_t screen = SCREEN_WIFI_CONFIG;
        esp_event_post_to(view_event_handle, VIEW_EVENT_BASE, VIEW_EVENT_SCREEN_START,
                          &screen, sizeof(screen), portMAX_DELAY);
    }

    while (!atomic_load(&shutting_down)) {
        struct wifi_command command;
        if (xQueueReceive(commands, &command, 0) == pdTRUE) {
            configured = apply_command(&command);
            wifi_recovery_reset(&state, configured, esp_timer_get_time());
        }

        // 即使错过了事件，也按实际 STA 和 netif 状态纠正显示。接口关闭后可能还留有旧地址。
        bool lost = atomic_exchange(&disconnected, false);
        wifi_ap_record_t ap = {0};
        esp_netif_ip_info_t info = {0};
        // 认证阶段也可能读到 AP 和 RSSI。等 STA 接口真正启用后才开始 DHCP 倒计时，
        // 否则短暂的认证失败会反复清零掉线重试间隔。
        bool associated = configured && esp_netif_is_netif_up(station) &&
                          esp_wifi_sta_get_ap_info(&ap) == ESP_OK;
        bool has_ip = associated && esp_netif_get_ip_info(station, &info) == ESP_OK &&
                      info.ip.addr != 0;
        int64_t now = esp_timer_get_time();
        if (atomic_load(&shutting_down) || uxQueueMessagesWaiting(commands)) continue;
        enum station_action action = wifi_recovery_step(&state, now, associated, has_ip, lost);
        if (action != STATION_NONE) {
            ESP_LOGW(TAG, "recovery: %s", associated ? "DHCP timeout, restart STA" :
                     action == STATION_RESTART ? "join timeout, restart STA" : "retry association");
            if (action == STATION_RESTART) connect_station(true);
            else retry_association();
        }
        publish_status(&state, &ap, &info, now);
        // 关联过程中驱动会拒绝扫描，等连接有结果再扫描，避免显示空列表。
        if (state.phase != STATION_JOINING && atomic_exchange(&scan_requested, false)) {
            scan_and_publish_wifi_list();
        }
        xSemaphoreTake(wake, pdMS_TO_TICKS(1000));
    }
    driver_ok("shutdown", esp_wifi_stop());
    vTaskDelete(NULL);
}

int indicator_wifi_init(void)
{
    wake = xSemaphoreCreateBinary();
    commands = xQueueCreate(1, sizeof(struct wifi_command));
    ESP_ERROR_CHECK(wake && commands ? ESP_OK : ESP_ERR_NO_MEM);
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    station = esp_netif_create_default_wifi_sta();
    ESP_ERROR_CHECK(station ? ESP_OK : ESP_ERR_NO_MEM);

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, station_event, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, station_event, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_LOST_IP, station_event, NULL));
    const int32_t events[] = {VIEW_EVENT_WIFI_LIST_REQ, VIEW_EVENT_WIFI_CONNECT,
                              VIEW_EVENT_WIFI_CFG_DELETE, VIEW_EVENT_SHUTDOWN, VIEW_EVENT_FACTORY_RESET};
    for (unsigned i = 0; i < sizeof(events) / sizeof(events[0]); ++i) {
        ESP_ERROR_CHECK(esp_event_handler_instance_register_with(view_event_handle, VIEW_EVENT_BASE,
                        events[i], view_event, NULL, NULL));
    }
    ESP_ERROR_CHECK(xTaskCreate(wifi_task, "wifi", 6144, NULL, 10, NULL) == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
    return 0;
}
