#include "weather_forecast.h"

#include "cJSON.h"
#include <math.h>
#include <string.h>

bool weather_location_valid(const struct weather_location *location)
{
    return location->city[0] != '\0' &&
           isfinite(location->latitude) && fabs(location->latitude) <= 90 &&
           isfinite(location->longitude) && fabs(location->longitude) <= 180;
}

static bool iso_date_valid(const char *date)
{
    if (strlen(date) != 10) {
        return false;
    }
    for (size_t i = 0; i < 10; ++i) {
        if (i == 4 || i == 7) {
            if (date[i] != '-') {
                return false;
            }
        } else if (date[i] < '0' || date[i] > '9') {
            return false;
        }
    }
    return true;
}

// 接口把每天的日期、天气代码、气温和风况放在不同数组里。同一个索引代表同一天。
// 先写临时结果，三天的必填值都通过校验后，才替换上一次的预报。
bool weather_forecast_decode(const char *body, struct weather_forecast *forecast)
{
    cJSON *root = cJSON_ParseWithOpts(body, NULL, true);
    const cJSON *daily = cJSON_GetObjectItemCaseSensitive(root, "daily");
    const cJSON *dates = cJSON_GetObjectItemCaseSensitive(daily, "time");
    const cJSON *codes = cJSON_GetObjectItemCaseSensitive(daily, "weather_code");
    const cJSON *lows = cJSON_GetObjectItemCaseSensitive(daily, "temperature_2m_min");
    const cJSON *highs = cJSON_GetObjectItemCaseSensitive(daily, "temperature_2m_max");
    const cJSON *wind_speeds = cJSON_GetObjectItemCaseSensitive(daily, "wind_speed_10m_max");
    const cJSON *wind_directions = cJSON_GetObjectItemCaseSensitive(daily, "wind_direction_10m_dominant");
    struct weather_forecast parsed = {0};
    bool valid = cJSON_IsArray(dates) && cJSON_IsArray(codes) &&
                 cJSON_IsArray(lows) && cJSON_IsArray(highs);

    for (int i = 0; valid && i < STATION_FORECAST_DAYS; ++i) {
        const cJSON *date = cJSON_GetArrayItem(dates, i);
        const cJSON *code = cJSON_GetArrayItem(codes, i);
        const cJSON *low = cJSON_GetArrayItem(lows, i);
        const cJSON *high = cJSON_GetArrayItem(highs, i);
        valid = cJSON_IsString(date) && iso_date_valid(date->valuestring) &&
                cJSON_IsNumber(code) && code->valuedouble == code->valueint &&
                code->valueint >= 0 && code->valueint <= 99 &&
                cJSON_IsNumber(low) && cJSON_IsNumber(high) &&
                low->valuedouble >= -100 && low->valuedouble <= high->valuedouble &&
                high->valuedouble <= 80 &&
                (i == 0 || strcmp(parsed.days[i - 1].date, date->valuestring) < 0);
        if (valid) {
            struct weather_day *day = &parsed.days[i];
            memcpy(day->date, date->valuestring, sizeof(day->date));
            day->code = code->valueint;
            day->low_c = (int)lround(low->valuedouble);
            day->high_c = (int)lround(high->valuedouble);
            // Wind is optional so a missing daily value does not discard the forecast.
            const cJSON *speed = cJSON_IsArray(wind_speeds) ? cJSON_GetArrayItem(wind_speeds, i) : NULL;
            if (cJSON_IsNumber(speed) && speed->valuedouble >= 0 && speed->valuedouble <= 999) {
                day->wind_speed_kmh = (int)lround(speed->valuedouble);
                day->has_wind_speed = true;
            }
            const cJSON *direction = cJSON_IsArray(wind_directions) ? cJSON_GetArrayItem(wind_directions, i) : NULL;
            if (cJSON_IsNumber(direction) && direction->valuedouble >= 0 && direction->valuedouble <= 360) {
                day->wind_from_deg = (int)lround(direction->valuedouble) % 360;
                day->has_wind_direction = true;
            }
        }
    }
    cJSON_Delete(root);
    if (valid) {
        *forecast = parsed;
    }
    return valid;
}

// 表中每个值是进入下一档蒲福风级的最低风速，单位 km/h。
int weather_beaufort_force(int speed_kmh)
{
    static const int minimum_kmh[] = {1, 6, 12, 20, 29, 39, 50, 62, 75, 89, 103, 118};
    size_t force = 0;
    while (force < sizeof(minimum_kmh) / sizeof(minimum_kmh[0]) &&
           speed_kmh >= minimum_kmh[force]) {
        ++force;
    }
    return (int)force;
}

const char *weather_condition_label(int code)
{
    switch (code) {
        case 0: return "Clear";
        case 1: case 2: return "Partly cloudy";
        case 3: return "Overcast";
        case 45: case 48: return "Fog";
        case 51: case 53: case 55: return "Drizzle";
        case 56: case 57: case 66: case 67: return "Freezing rain";
        case 61: case 63: case 65: return "Rain";
        case 71: case 73: case 75: case 77: return "Snow";
        case 80: case 81: case 82: return "Showers";
        case 85: case 86: return "Snow showers";
        case 95: case 96: case 99: return "Thunderstorm";
        default: return "Unknown";
    }
}
