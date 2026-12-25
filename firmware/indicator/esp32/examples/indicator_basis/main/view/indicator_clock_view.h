#pragma once

#include "lvgl/lvgl.h"

// 把时钟入口绑定到首页时间区域。表盘在第一次点开时才创建。
void indicator_clock_view_init(lv_obj_t *home);
