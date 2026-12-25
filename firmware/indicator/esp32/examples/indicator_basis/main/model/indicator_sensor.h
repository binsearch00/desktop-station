#ifndef INDICATOR_SENSOR_H
#define INDICATOR_SENSOR_H

#include "config.h"
#include "view_data.h"
#include <stdbool.h>
#include <stdint.h>


#ifdef __cplusplus
extern "C" {
#endif

int indicator_sensor_init(void);
// 0 表示立即停止，非零表示让 RP2040 发出一次有时限的短鸣。
bool indicator_sensor_beep(uint32_t duration_ms);

#ifdef __cplusplus
}
#endif

#endif
