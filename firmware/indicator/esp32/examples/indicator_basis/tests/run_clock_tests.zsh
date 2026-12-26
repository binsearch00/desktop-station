#!/bin/zsh
# 从任意目录运行。直接编译工程自带的 LVGL 和时钟页面，模拟设备接口。
set -eu
tests=${0:A:h}
app=${tests:h}
main=$app/main
components=$app/../../components
lvgl=$components/lvgl
out=${app:h:h:h:h:h}/work/tests/clock
mkdir -p "$out"

clang -std=c11 -Wall -Wextra -Werror -I"$main/model" "$tests/countdown_test.c" \
    "$main/model/indicator_countdown.c" -o "$out/countdown-test"
"$out/countdown-test"

# ESP-IDF 头文件替身只放在主机测试目录，不参与固件编译。
cat > "$out/config.h" <<'EOF'
#pragma once
#include <stddef.h>
#include <stdbool.h>
#include <stdio.h>
typedef int esp_err_t;
#define ESP_OK 0
#define ESP_FAIL -1
#define ESP_LOGI(...) ((void)0)
#define ESP_LOGW(...) ((void)0)
EOF
echo '#define ESP_ERR_NVS_NOT_FOUND 1' > "$out/nvs.h"
echo '// No display configuration needed.' > "$out/view_data.h"
echo '#include <stdint.h>
int64_t esp_timer_get_time(void);' > "$out/esp_timer.h"

clang -std=gnu11 -Werror=implicit-function-declaration -Dtime=mock_time \
    -DLV_CONF_SKIP=1 '-DLV_MEM_SIZE=(256U*1024U)' -DLV_COLOR_DEPTH=16 \
    -DLV_USE_FLEX=1 -DLV_USE_ARC=1 -DLV_USE_ROLLER=1 \
    -DLV_FONT_MONTSERRAT_{16,18,20,22,24,36,48}=1 \
    -I"$out" -I"$components" -I"$lvgl" -I"$main/view" -I"$main/model" \
    "$lvgl"/src/**/*.c "$main"/model/indicator_{alarm,countdown}.c \
    "$main"/view/clock_widgets.c "$main"/view/indicator_{alarm,countdown,clock}_view.c \
    "$tests/clock_ui_test.c" -o "$out/clock-ui-test"
"$out/clock-ui-test"
