#ifndef STATION_SETTINGS_VIEW_H
#define STATION_SETTINGS_VIEW_H

#include "outdoor_sample.h"

void indicator_settings_view_init(const char *version, const char *date);
void indicator_settings_view_update_outdoor(const struct outdoor_firmware_version *version);

#endif
