#include "indicator_time.h"
#include "esp_sntp.h"
#include "esp_netif.h"
#include "freertos/semphr.h"
#include <stdatomic.h>
#include <stdlib.h>
#include "nvs.h"
#include "esp_timer.h"

#define TIME_CFG_STORAGE  "time-cfg"

struct indicator_time
{
    struct view_data_time_cfg cfg;
    char net_zone[64];
};

static const char *TAG = "time";

static struct indicator_time __g_time_model;
static SemaphoreHandle_t       __g_data_mutex;

static esp_timer_handle_t   view_update_timer_handle;
static atomic_bool manual_time_set;

// 网络任务需要一个合理的日历时间，才能校验证书有效期和 Mac 心跳时间戳。
bool indicator_time_network_ready(void)
{
    // A cold start begins at the Unix epoch, before TLS dates can be checked.
    return time(NULL) >= 1577836800;
}

// 手动设时也能显示时钟。网络任务另外检查当前时间是否达到可用门槛。
bool indicator_time_display_ready(void)
{
    return atomic_load(&manual_time_set) || indicator_time_network_ready();
}

static void __time_cfg_set(struct view_data_time_cfg *p_cfg )
{
    xSemaphoreTake(__g_data_mutex, portMAX_DELAY);
    memcpy( &__g_time_model.cfg, p_cfg, sizeof(struct view_data_time_cfg));
    xSemaphoreGive(__g_data_mutex);
}

static void __time_cfg_get(struct view_data_time_cfg *p_cfg )
{
    xSemaphoreTake(__g_data_mutex, portMAX_DELAY);
    memcpy(p_cfg, &__g_time_model.cfg, sizeof(struct view_data_time_cfg));
    xSemaphoreGive(__g_data_mutex);
}


static void __time_cfg_save(struct view_data_time_cfg *p_cfg )
{
    esp_err_t ret = 0;
    ret = indicator_storage_write(TIME_CFG_STORAGE, (void *)p_cfg, sizeof(struct view_data_time_cfg));
    if( ret != ESP_OK ) {
        ESP_LOGI(TAG, "cfg write err:%d", ret);
    } else {
        ESP_LOGI(TAG, "cfg write successful");
    }
}

static void __time_cfg_print(struct view_data_time_cfg *p_cfg )
{
    printf( "time_format_24:%d, auto_update:%d, time:%d, auto_update_zone:%d, zone:%d, daylight:%d\n",  \
      (bool) p_cfg->time_format_24, (bool)p_cfg->auto_update, (long)p_cfg->time, (bool)p_cfg->auto_update_zone, (int8_t)p_cfg->zone, (bool)p_cfg->daylight);
}


static void __time_sync_notification_cb(struct timeval *tv)
{
    ESP_LOGI("ntp", "Notification of a time synchronization event");
    struct view_data_time_cfg cfg;
    __time_cfg_get(&cfg);
    bool time_format_24 = cfg.time_format_24;
    esp_event_post_to(view_event_handle, VIEW_EVENT_BASE, VIEW_EVENT_TIME,
                      &time_format_24, sizeof(time_format_24), 0);
}

static void __time_sync_enable(void)
{
    if (!esp_sntp_enabled()) {
        esp_sntp_init();
    }
}

static void __time_sync_stop(void)
{
    if (esp_sntp_enabled()) {
        esp_sntp_stop();
    }
}

static void __time_zone_set(struct view_data_time_cfg *p_cfg)
{
    char zone[64] = {0};
    if (p_cfg->auto_update_zone) {
#ifdef CONFIG_STATION_CLOCK_USE_IP_ZONE
        xSemaphoreTake(__g_data_mutex, portMAX_DELAY);
        memcpy(zone, __g_time_model.net_zone, sizeof(zone));
        xSemaphoreGive(__g_data_mutex);
#endif
        if (zone[0] == '\0') {
            snprintf(zone, sizeof(zone), "UTC%+d", -CONFIG_STATION_DEFAULT_UTC_OFFSET);
        }
    } else {
        int offset = p_cfg->zone + (p_cfg->daylight ? 1 : 0);
        snprintf(zone, sizeof(zone), "UTC%+d", -offset);
    }
    // 系统时钟仍保存 UTC。TZ 只决定 localtime_r 等函数把 UTC 转成哪一个本地时间。
    setenv("TZ", zone, 1);
    tzset();
}

static void __time_cfg(struct view_data_time_cfg *p_cfg, bool set_time)
{
    __time_zone_set(p_cfg);
    if( p_cfg->auto_update ) {
        __time_sync_enable();
    } else {
        __time_sync_stop();
        struct timeval timestamp = { p_cfg->time, 0 };
        if (set_time && settimeofday(&timestamp, NULL) == 0) {
            atomic_store(&manual_time_set, true);
        }
    }
}

// 定时器每秒检查一次，只有分钟、格式或就绪状态变化时才通知首页。
static void __time_view_update_callback(void* arg)
{
    static time_t last_minute = -1;
    static bool last_format;
    static bool last_ready;
    time_t minute = time(NULL) / 60;
    struct view_data_time_cfg cfg;
    __time_cfg_get(&cfg);
    bool ready = indicator_time_display_ready();
    if (minute != last_minute || cfg.time_format_24 != last_format || ready != last_ready) {
        if (esp_event_post_to(view_event_handle, VIEW_EVENT_BASE, VIEW_EVENT_TIME,
                             &cfg.time_format_24, sizeof(cfg.time_format_24), 0) == ESP_OK) {
            last_minute = minute;
            last_format = cfg.time_format_24;
            last_ready = ready;
        }
    }
}

static void __time_view_update_init(void)
{
    const esp_timer_create_args_t timer_args = {
            .callback = &__time_view_update_callback,
            /* argument specified here will be passed to timer callback function */
            .arg = (void*) view_update_timer_handle,
            .name = "time update"
    };
    ESP_ERROR_CHECK( esp_timer_create(&timer_args, &view_update_timer_handle));
    ESP_ERROR_CHECK(esp_timer_start_periodic(view_update_timer_handle, 1000000)); //1s
}


static void __view_event_handler(void* handler_args, esp_event_base_t base, int32_t id, void* event_data)
{
    switch (id)
    {
        case VIEW_EVENT_TIME_CFG_APPLY: {
            struct view_data_time_cfg * p_cfg = (struct view_data_time_cfg *)event_data;
            ESP_LOGI(TAG, "event: VIEW_EVENT_TIME_CFG_APPLY");
            __time_cfg_print(p_cfg);
            __time_cfg_set(p_cfg);
            __time_cfg_save(p_cfg);
            __time_cfg(p_cfg, p_cfg->set_time);  //config;

            bool time_format_24 = p_cfg->time_format_24;
            esp_event_post_to(view_event_handle, VIEW_EVENT_BASE, VIEW_EVENT_TIME,
                              &time_format_24, sizeof(time_format_24), 0);
            break;
        }
    default:
        break;
    }
}

static void on_ip_ready(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    struct view_data_time_cfg cfg;
    __time_cfg_get(&cfg);
    if (cfg.auto_update && !esp_sntp_restart()) {
        __time_sync_enable();
    }
}


static void __time_cfg_restore(void)
{

    esp_err_t ret = 0;
    struct view_data_time_cfg cfg = {0};
    
    size_t len = sizeof(cfg);
    
    ret = indicator_storage_read(TIME_CFG_STORAGE, (void *)&cfg, &len);
    if( ret == ESP_OK  && len== (sizeof(cfg)) ) {
        ESP_LOGI(TAG, "cfg read successful");
        __time_cfg_set(&cfg);
    } else {
        // err or not find
        if( ret == ESP_ERR_NVS_NOT_FOUND) {
            ESP_LOGI(TAG, "cfg not find");
        }else {
            ESP_LOGI(TAG, "cfg read err:%d", ret);
        }

        cfg.auto_update = true;
        cfg.auto_update_zone = true;
        cfg.daylight = false;
        cfg.time_format_24 = true;
        cfg.zone = CONFIG_STATION_DEFAULT_UTC_OFFSET;
        cfg.time = 0;
        __time_cfg_set(&cfg);
    }
}

int indicator_time_init(void)
{
    __g_data_mutex  =  xSemaphoreCreateMutex();

    memset(__g_time_model.net_zone, 0 , sizeof(__g_time_model.net_zone));

    __time_cfg_restore();

    esp_sntp_setoperatingmode(SNTP_OPMODE_POLL);
    esp_sntp_setservername(0, "pool.ntp.org");
#if CONFIG_LWIP_SNTP_MAX_SERVERS > 1
    esp_sntp_setservername(1, "cn.ntp.org.cn");
#endif
    esp_sntp_set_time_sync_notification_cb(__time_sync_notification_cb);
    
    struct view_data_time_cfg cfg;
    __time_cfg_get(&cfg);
    __time_cfg(&cfg, true);
    esp_event_post_to(view_event_handle, VIEW_EVENT_BASE, VIEW_EVENT_TIME_CFG_UPDATE, &cfg, sizeof(cfg), portMAX_DELAY);

    __time_view_update_init();

    ESP_ERROR_CHECK(esp_event_handler_instance_register_with(view_event_handle, 
                                                            VIEW_EVENT_BASE, VIEW_EVENT_TIME_CFG_APPLY, 
                                                            __view_event_handler, NULL, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_ip_ready, NULL));
    return 0;
}

void indicator_time_net_zone_set(const char *zone)
{
    xSemaphoreTake(__g_data_mutex, portMAX_DELAY);
    snprintf(__g_time_model.net_zone, sizeof(__g_time_model.net_zone), "%s", zone);
    xSemaphoreGive(__g_data_mutex);

    struct view_data_time_cfg cfg;
    __time_cfg_get(&cfg);

    if (cfg.auto_update_zone) {
        __time_zone_set(&cfg);
    }
    bool time_format_24 = cfg.time_format_24;
    esp_event_post_to(view_event_handle, VIEW_EVENT_BASE, VIEW_EVENT_TIME, &time_format_24, sizeof(time_format_24), portMAX_DELAY);
}
