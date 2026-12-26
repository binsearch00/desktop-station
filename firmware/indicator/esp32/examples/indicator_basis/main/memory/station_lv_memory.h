#pragma once

#include <stdlib.h>
#include "esp_heap_caps.h"

// LVGL 的控件和文字通常小于默认的 16 KiB 门槛，逐个申请时容易占满片内内存。
// 优先放入可按字节访问的 PSRAM，申请失败再交给普通堆。驱动专用缓冲区不走这里。
static inline void *station_lv_malloc(size_t size)
{
    return heap_caps_malloc_prefer(size, 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT,
                                   MALLOC_CAP_DEFAULT | MALLOC_CAP_8BIT);
}

// 标签文字更新时也要沿用同一策略，避免扩容后又回到片内内存。
static inline void *station_lv_realloc(void *ptr, size_t size)
{
    return heap_caps_realloc_prefer(ptr, size, 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT,
                                    MALLOC_CAP_DEFAULT | MALLOC_CAP_8BIT);
}
