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

int indicator_model_init(void)
{
    indicator_storage_init();
    indicator_history_restore();
    indicator_outdoor_ble_init();
    indicator_sensor_init();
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
