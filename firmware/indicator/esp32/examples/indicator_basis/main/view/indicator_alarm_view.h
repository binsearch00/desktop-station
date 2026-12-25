#pragma once
#include "lvgl/lvgl.h"

void indicator_alarm_view_init(void);
void indicator_alarm_view_bind(lv_obj_t *card);
void indicator_alarm_view_shutdown(void);
bool indicator_alarm_needs_display(void);
