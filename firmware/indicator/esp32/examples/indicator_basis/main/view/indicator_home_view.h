#ifndef STATION_INDICATOR_HOME_VIEW_H
#define STATION_INDICATOR_HOME_VIEW_H

#include <stdbool.h>
#include <time.h>

void indicator_home_view_init(void);
void indicator_home_view_update_clock(const struct tm *local, bool time_format_24);

#endif
