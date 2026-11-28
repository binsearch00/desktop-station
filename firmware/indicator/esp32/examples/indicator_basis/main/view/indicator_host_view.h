#ifndef STATION_INDICATOR_HOST_VIEW_H
#define STATION_INDICATOR_HOST_VIEW_H

#include "host_status.h"

void indicator_host_view_init(void);
void indicator_host_view_update(const struct host_status *status);

#endif
