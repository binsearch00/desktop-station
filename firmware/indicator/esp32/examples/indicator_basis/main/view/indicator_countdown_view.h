#pragma once
#include "lvgl/lvgl.h"

void indicator_countdown_view_bind(lv_obj_t *card);
bool indicator_countdown_due(void);
// 返回刚到期的计时总分钟数，0 表示本次没有新的提醒。
unsigned indicator_countdown_poll(void);
