#ifndef INDICATOR_TIME_H
#define INDICATOR_TIME_H

#include "config.h"
#include "view_data.h"
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif


//ntp sync
int indicator_time_init(void);
bool indicator_time_display_ready(void);
bool indicator_time_network_ready(void);

// set TZ
void indicator_time_net_zone_set(const char *zone);

#ifdef __cplusplus
}
#endif

#endif
