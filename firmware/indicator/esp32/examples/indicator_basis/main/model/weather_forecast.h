#ifndef STATION_WEATHER_FORECAST_H
#define STATION_WEATHER_FORECAST_H

#include <stdbool.h>
#include <time.h>

#define STATION_FORECAST_DAYS 3

struct weather_location {
    char city[32];
    double latitude;
    double longitude;
};

struct weather_day {
    char date[11];
    int code;
    int low_c;
    int high_c;
    int wind_speed_kmh;
    int wind_from_deg;
    bool has_wind_speed;
    bool has_wind_direction;
};

struct weather_forecast {
    struct weather_day days[STATION_FORECAST_DAYS];
};

enum weather_status {
    WEATHER_UNCONFIGURED,
    WEATHER_LOCATING,
    WEATHER_WAITING_NETWORK,
    WEATHER_WAITING_CLOCK,
    WEATHER_FETCHING,
    WEATHER_ONLINE,
    WEATHER_OFFLINE,
    WEATHER_UNAVAILABLE,
};

struct weather_view_data {
    enum weather_status status;
    struct weather_location location;
    struct weather_forecast forecast;
    time_t fetched_at;
    bool has_forecast;
    bool stale;
    bool automatic;
};

bool weather_location_valid(const struct weather_location *location);
bool weather_forecast_decode(const char *body, struct weather_forecast *forecast);
const char *weather_condition_label(int code);
int weather_beaufort_force(int speed_kmh);

#endif
