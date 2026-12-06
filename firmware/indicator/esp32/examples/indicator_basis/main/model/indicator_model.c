#include "indicator_model.h"
#include "indicator_history.h"
#include "indicator_storage.h"
#include "indicator_wifi.h"
#include "indicator_display.h"
#include "indicator_time.h"
#include "indicator_btn.h"
#include "indicator_city.h"
#include "indicator_weather.h"
#include "host_status.h"
#include "outdoor_sample.h"

// 这里是各后台功能的启动清单。改天气、传感器或 Mac 联动时，从对应的 init 函数追下去。
int indicator_model_init(void)
{
    // 先打开本地设置存储并恢复历史，再让传感器开始上报新读数。
    indicator_storage_init();
    indicator_history_restore();
    indicator_outdoor_ble_init();
    indicator_sensor_init();
    // Wi-Fi 先建立系统网络事件循环，后面的时钟和定位模块在这里注册联网事件。
    indicator_wifi_init();
    indicator_time_init();
    indicator_weather_init();
    indicator_host_link_init();
#if defined(CONFIG_STATION_WEATHER_AUTO_LOCATION) || defined(CONFIG_STATION_CLOCK_USE_IP_ZONE)
    indicator_city_init();
#endif
    indicator_display_init();  // lcd bl on
    indicator_btn_init();
}
