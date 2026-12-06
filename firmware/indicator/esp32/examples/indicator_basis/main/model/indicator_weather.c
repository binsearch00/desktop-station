#include "indicator_weather.h"
#include "indicator_time.h"
#include "weather_forecast.h"

#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/queue.h"
#include <stdio.h>
#include <stdlib.h>

// 从 Open-Meteo 读取三天预报。此任务管理选址、联网、重试和缓存，解析规则在 weather_forecast.c。
#define WEATHER_RESPONSE_SIZE 4096
#define WEATHER_REFRESH_US (30LL * 60 * 1000000)
#define WEATHER_RETRY_US (60LL * 1000000)
#define WEATHER_STALE_US (2LL * 60 * 60 * 1000000)

static const char *TAG = "station_weather";
static QueueHandle_t location_queue;

struct weather_response {
    size_t length;
    bool overflow;
    char body[WEATHER_RESPONSE_SIZE];
};

static bool parse_coordinate(const char *text, double *value)
{
    char *end;
    *value = strtod(text, &end);
    return end != text && *end == '\0';
}

static bool configured_location(struct weather_location *location)
{
    snprintf(location->city, sizeof(location->city), "%s", CONFIG_STATION_WEATHER_CITY);
    return parse_coordinate(CONFIG_STATION_WEATHER_LATITUDE, &location->latitude) &&
           parse_coordinate(CONFIG_STATION_WEATHER_LONGITUDE, &location->longitude) &&
           weather_location_valid(location);
}

static bool station_has_ip(void)
{
    wifi_ap_record_t access_point;
    esp_netif_ip_info_t address;
    esp_netif_t *station = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    return station != NULL && esp_wifi_sta_get_ap_info(&access_point) == ESP_OK &&
           esp_netif_get_ip_info(station, &address) == ESP_OK && address.ip.addr != 0;
}

// HTTP 正文可能分几次到达。先拼入有限长的缓冲区，完整性通过后再交给 JSON 解析。
static esp_err_t append_response(esp_http_client_event_t *event)
{
    struct weather_response *response = event->user_data;
    if (event->event_id == HTTP_EVENT_ON_DATA && event->data_len > 0) {
        size_t received = (size_t)event->data_len;
        if (received >= sizeof(response->body) - response->length) {
            response->overflow = true;
            return ESP_FAIL;
        }
        memcpy(response->body + response->length, event->data, received);
        response->length += received;
        response->body[response->length] = '\0';
    }
    return ESP_OK;
}

static bool fetch_forecast(const struct weather_location *location,
                           struct weather_response *response,
                           struct weather_forecast *forecast)
{
    char url[320];
    int length = snprintf(url, sizeof(url),
             "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
             "&daily=weather_code,temperature_2m_min,temperature_2m_max"
             ",wind_speed_10m_max,wind_direction_10m_dominant"
             "&timezone=auto&forecast_days=3&temperature_unit=celsius&wind_speed_unit=kmh",
             location->latitude, location->longitude);
    if (length < 0 || (size_t)length >= sizeof(url)) {
        return false;
    }

    const esp_http_client_config_t config = {
        .url = url,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .disable_auto_redirect = true,
        .timeout_ms = 8000,
        .event_handler = append_response,
        .user_data = response,
    };
    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (client == NULL) {
        return false;
    }
    response->length = 0;
    response->overflow = false;
    response->body[0] = '\0';
    esp_err_t result = esp_http_client_perform(client);
    int status = esp_http_client_get_status_code(client);
    bool complete = esp_http_client_is_complete_data_received(client);
    esp_http_client_cleanup(client);

    if (result != ESP_OK || status != 200 || !complete || response->overflow ||
        !weather_forecast_decode(response->body, forecast)) {
        ESP_LOGW(TAG, "Forecast unavailable (HTTP %d, %s)", status, esp_err_to_name(result));
        return false;
    }
    return true;
}

static void publish_weather(const struct weather_view_data *view, bool *dirty)
{
    if (*dirty && esp_event_post_to(view_event_handle, VIEW_EVENT_BASE, VIEW_EVENT_WEATHER,
                                   view, sizeof(*view), pdMS_TO_TICKS(250)) == ESP_OK) {
        *dirty = false;
    }
}

static void weather_task(void *arg)
{
    struct weather_view_data view = {0};
    bool have_location = configured_location(&view.location);
    bool dirty = true;
    int64_t next_fetch = 0;
    int64_t fetched_at_us = 0;

    if (!have_location && location_queue == NULL) {
        view.status = WEATHER_UNCONFIGURED;
        publish_weather(&view, &dirty);
        vTaskDelete(NULL);
        return;
    }

    struct weather_response *response = malloc(sizeof(*response));
    if (response == NULL) {
        view.status = WEATHER_UNAVAILABLE;
        publish_weather(&view, &dirty);
        vTaskDelete(NULL);
        return;
    }

    while (true) {
        // 固定配置先提供地点，自动定位可随后替换。经纬度变化时，旧城市预报应立即清掉。
        struct weather_location detected;
        if (location_queue != NULL && xQueueReceive(location_queue, &detected, 0) == pdTRUE) {
            if (!have_location || view.location.latitude != detected.latitude ||
                view.location.longitude != detected.longitude) {
                view.has_forecast = false;
                view.fetched_at = 0;
                next_fetch = 0;
            }
            view.location = detected;
            view.automatic = true;
            have_location = true;
            dirty = true;
        }

        int64_t now = esp_timer_get_time();
        enum weather_status status = view.status;
        if (!have_location) {
            status = WEATHER_LOCATING;
        } else if (!station_has_ip()) {
            status = view.has_forecast ? WEATHER_OFFLINE : WEATHER_WAITING_NETWORK;
            next_fetch = 0;
        } else if (!indicator_time_network_ready()) {
            status = WEATHER_WAITING_CLOCK;
            next_fetch = 0;
        } else if (now >= next_fetch) {
            if (!view.has_forecast) {
                view.status = WEATHER_FETCHING;
                dirty = true;
                publish_weather(&view, &dirty);
            }
            if (fetch_forecast(&view.location, response, &view.forecast)) {
                status = WEATHER_ONLINE;
                view.has_forecast = true;
                view.fetched_at = time(NULL);
                fetched_at_us = esp_timer_get_time();
                next_fetch = fetched_at_us + WEATHER_REFRESH_US;
                dirty = true;
                ESP_LOGI(TAG, "Forecast updated for %s%s", view.location.city,
                         view.automatic ? " (IP estimate)" : "");
            } else {
                status = WEATHER_UNAVAILABLE;
                next_fetch = esp_timer_get_time() + WEATHER_RETRY_US;
            }
        }

        // 失联或请求失败时，保留本次开机同一地点最后一次成功的预报，并标注缓存状态。
        bool stale = view.has_forecast &&
                     (status != WEATHER_ONLINE || now - fetched_at_us >= WEATHER_STALE_US);
        if (stale != view.stale) {
            ESP_LOGI(TAG, "Forecast freshness=%s", stale ? "stale" : "fresh");
        }
        dirty |= view.status != status || view.stale != stale;
        view.status = status;
        view.stale = stale;
        publish_weather(&view, &dirty);
        vTaskDelay(pdMS_TO_TICKS(2000));
    }
}

#ifdef CONFIG_STATION_WEATHER_AUTO_LOCATION
static void on_location(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    const struct weather_location *location = data;
    if (weather_location_valid(location)) {
        xQueueOverwrite(location_queue, location);
    }
}
#endif

void indicator_weather_init(void)
{
#ifdef CONFIG_STATION_WEATHER_AUTO_LOCATION
    location_queue = xQueueCreate(1, sizeof(struct weather_location));
    if (location_queue != NULL) {
        ESP_ERROR_CHECK(esp_event_handler_register_with(view_event_handle, VIEW_EVENT_BASE,
                                                        VIEW_EVENT_WEATHER_LOCATION, on_location, NULL));
    } else {
        ESP_LOGW(TAG, "Unable to allocate automatic location queue");
    }
#endif
    if (xTaskCreate(weather_task, "station_weather", 8192, NULL, 4, NULL) != pdPASS) {
        ESP_LOGW(TAG, "Unable to start the forecast task");
        struct weather_view_data view = {.status = WEATHER_UNAVAILABLE};
        esp_event_post_to(view_event_handle, VIEW_EVENT_BASE, VIEW_EVENT_WEATHER,
                          &view, sizeof(view), pdMS_TO_TICKS(250));
    }
}
