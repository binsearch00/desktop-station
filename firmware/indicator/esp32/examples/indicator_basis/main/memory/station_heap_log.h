#pragma once

#include "esp_heap_caps.h"
#include "esp_log.h"

// 总余量不能说明一次能分配多少字节。记录片内最大连续块，便于排查驱动申请失败。
static inline void station_log_heap(const char *stage)
{
    const uint32_t caps = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
    ESP_LOGI("station_mem", "%s internal free=%u largest=%u minimum=%u psram free=%u",
             stage, (unsigned)heap_caps_get_free_size(caps),
             (unsigned)heap_caps_get_largest_free_block(caps),
             (unsigned)heap_caps_get_minimum_free_size(caps),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
}
