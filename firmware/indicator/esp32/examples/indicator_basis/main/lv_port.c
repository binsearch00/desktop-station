#include "esp_heap_caps.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "rom/cache.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "lvgl.h"
#include "lv_port.h"
#include "bsp_board.h"
#include "bsp_lcd.h"
#include "indev/indev.h"
#include "sdkconfig.h"

#include "indicator_display.h"
#include "indicator_alarm_view.h"

#define LV_PORT_BUFFER_HEIGHT           (brd->LCD_HEIGHT)
#define LV_PORT_BUFFER_MALLOC           (MALLOC_CAP_SPIRAM)
// #define LV_PORT_BUFFER_HEIGHT           (100)
// #define LV_PORT_BUFFER_MALLOC           (MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)

#define LV_PORT_TASK_DELAY_MS           (5)


// LVGL 与屏幕、触摸驱动的连接层。业务页面在 view 目录，这里管刷新时机和硬件回调。
static char *TAG = "lvgl_port";
static lv_disp_drv_t disp_drv;
static lv_indev_t *indev_touchpad = NULL;
static lv_indev_t *indev_button = NULL;
static SemaphoreHandle_t lvgl_mutex = NULL;
static TaskHandle_t lvgl_task_handle;

#ifndef CONFIG_LCD_TASK_PRIORITY
#define CONFIG_LCD_TASK_PRIORITY    5
#endif

static void lv_port_disp_init(void);
static void lv_port_indev_init(void);
static bool lv_port_flush_ready(void);
static bool lv_port_flush_is_last(void);
static IRAM_ATTR void touchpad_read(lv_indev_drv_t *indev_drv, lv_indev_data_t *data);
static void disp_flush(lv_disp_drv_t *disp_drv, const lv_area_t *area, lv_color_t *color_p);
static esp_err_t lv_port_tick_init(void);
static void lvgl_task(void *args);
static void lv_port_direct_mode_copy(void);

static void log_page_loaded(lv_event_t *event)
{
    ESP_LOGI("ui_page", "loaded screen=%s", (const char *)lv_event_get_user_data(event));
}

void lv_port_watch_screen(lv_obj_t *screen, const char *name)
{
    lv_obj_add_event_cb(screen, log_page_loaded, LV_EVENT_SCREEN_LOADED, (void *)name);
}

#if !CONFIG_LCD_AVOID_TEAR
#define RGB_TEST_DURATION_US (8LL * 1000000)
static bool rgb_test_requested;
static int64_t rgb_test_end_us;

// 四色条直接送入 LCD 驱动，用来区分屏幕驱动是否仍工作和正常界面是否能画出来。
static void start_rgb_test(void)
{
    const board_res_desc_t *board = bsp_board_get_description();
    const size_t width = board->LCD_WIDTH;
    const size_t height = board->LCD_HEIGHT;
    lv_disp_draw_buf_t *buffer = disp_drv.draw_buf;
    if (board->LCD_IFACE != LCD_IFACE_RGB || sizeof(lv_color_t) != 2 ||
        !buffer || !buffer->buf1 || buffer->size < width * height) {
        ESP_LOGW(TAG, "RGB test unavailable for this display buffer");
        return;
    }

    const lv_color_t colors[] = {
        lv_color_hex(0xFF0000), lv_color_hex(0x00FF00),
        lv_color_hex(0x0000FF), lv_color_hex(0xFFFF00),
    };
    const size_t bar_count = sizeof(colors) / sizeof(colors[0]);
    lv_color_t *pixels = buffer->buf1;
    for (size_t y = 0; y < height; ++y) {
        for (size_t x = 0; x < width; ++x) {
            pixels[y * width + x] = colors[x * bar_count / width];
        }
    }
    bsp_lcd_flush(0, 0, width, height, pixels);
    rgb_test_end_us = esp_timer_get_time() + RGB_TEST_DURATION_US;
    ESP_LOGI(TAG, "RGB test pattern started");
}

static bool rgb_test_is_active(void)
{
    if ((rgb_test_requested || rgb_test_end_us) && indicator_alarm_needs_display()) {
        rgb_test_requested = false;
        rgb_test_end_us = 0;
        lv_obj_invalidate(lv_scr_act());
        return false;
    }
    if (rgb_test_requested) {
        rgb_test_requested = false;
        start_rgb_test();
    }
    if (!rgb_test_end_us) {
        return false;
    }
    if (esp_timer_get_time() < rgb_test_end_us) {
        return true;
    }
    // 八秒后标记当前页需要重绘，避免正常界面接管后还保留自检图案。
    rgb_test_end_us = 0;
    lv_obj_invalidate(lv_scr_act());
    ESP_LOGI(TAG, "RGB test ended; normal display resumed");
    return false;
}
#endif

void lv_port_request_rgb_test(void)
{
#if !CONFIG_LCD_AVOID_TEAR
    // 实体键回调只提交请求，由绘图任务接手，避免两个任务同时写显示缓冲。
    lv_port_sem_take();
    rgb_test_requested = true;
    lv_port_sem_give();
#endif
}

void lv_port_init(void)
{
    lv_init();
    lv_port_disp_init();
    lv_port_indev_init();
    lv_port_tick_init();

    lvgl_mutex = xSemaphoreCreateMutex();
    xTaskCreate(lvgl_task, "lvgl_task", 4096 * 4, NULL, CONFIG_LCD_TASK_PRIORITY, &lvgl_task_handle);
}

void lv_port_sem_take(void)
{
    TaskHandle_t task = xTaskGetCurrentTaskHandle();
    if (lvgl_task_handle != task) {
        xSemaphoreTake(lvgl_mutex, portMAX_DELAY);
    }
}

void lv_port_sem_give(void)
{
    TaskHandle_t task = xTaskGetCurrentTaskHandle();
    if (lvgl_task_handle != task) {
        xSemaphoreGive(lvgl_mutex);
    }
}

/**
 * @brief Tell LVGL that LCD flush done.
 *
 * @return true Call `portYIELD_FROM_ISR()` after esp-lcd ISR return.
 * @return false Do nothing after esp-lcd ISR return.v
 */
static bool lv_port_flush_ready(void)
{
    /* Inform the graphics library that you are ready with the flushing */
    lv_disp_flush_ready(&disp_drv);

    /* portYIELD_FROM_ISR (true) or not (false). */
    return false;
}

static bool lv_port_flush_is_last(void)
{
    return lv_disp_flush_is_last(&disp_drv);
}

/**
 * @brief LCD flush function callback for LVGL.
 *
 * @param disp_drv
 * @param area
 * @param color_p
 */
static void disp_flush(lv_disp_drv_t *disp_drv, const lv_area_t *area, lv_color_t *color_p)
{
    (void)disp_drv;

    /*The most simple case (but also the slowest) to put all pixels to the screen one-by-one*/
    bsp_lcd_flush(area->x1, area->y1, area->x2 + 1, area->y2 + 1, (uint8_t *) color_p);
}

static void button_read(lv_indev_drv_t *indev_drv, lv_indev_data_t *data)
{
    // static uint8_t prev_btn_id = 0;
    static uint32_t last_key = 0;

    /* Read touch point(s) via touch IC */
    indev_data_t indev_data;
    if (ESP_OK != indev_get_major_value(&indev_data)) {
        ESP_LOGE(TAG, "Failed read input device value");
        return;
    }

    /*Get the pressed button's ID*/
    if (indev_data.btn_val & 0x02) {
        last_key = LV_KEY_ENTER;
        data->state = LV_INDEV_STATE_PRESSED;
        ESP_LOGD(TAG, "ok");
    } else if (indev_data.btn_val & 0x04) {
        data->state = LV_INDEV_STATE_PRESSED;
        last_key = LV_KEY_PREV;
        ESP_LOGD(TAG, "prev");
    } else if (indev_data.btn_val & 0x01) {
        data->state = LV_INDEV_STATE_PRESSED;
        last_key = LV_KEY_NEXT;
        ESP_LOGD(TAG, "next");
    } else {
        data->state = LV_INDEV_STATE_RELEASED;
    }
    data->key = last_key;
}

/**
 * @brief Read touchpad data.
 *
 * @param indev_drv
 * @param data
 * @return IRAM_ATTR
 */
static IRAM_ATTR void touchpad_read(lv_indev_drv_t *indev_drv, lv_indev_data_t *data)
{
    uint8_t tp_num = 0;
    static uint16_t x = 0, y = 0, btn_val = 0;
    /* Read touch point(s) via touch IC */
    indev_data_t indev_data;
    if (ESP_OK != indev_get_major_value(&indev_data)) {
        return;
    }
    /* FT series touch IC might return 0xff before first touch. */
    if (indev_data.pressed) {
        data->state = LV_INDEV_STATE_PR;
        data->point.x = CONFIG_LCD_EVB_SCREEN_WIDTH - indev_data.x;
        data->point.y = CONFIG_LCD_EVB_SCREEN_HEIGHT - indev_data.y;
        x = data->point.x;
        y = data->point.y;

        indicator_display_sleep_restart();
    } else {
        data->state = LV_INDEV_STATE_REL;
        data->point.x = x;
        data->point.y = y;
    }
    //ESP_LOGI(TAG, "Touch (%u) : [%3u, %3u] - 0x%02X", indev_data.pressed, data->point.x, data->point.y, indev_data.btn_val);
}

/**
 * @brief Initialize display driver for LVGL.
 *
 */
static void lv_port_disp_init(void)
{
    static lv_disp_draw_buf_t disp_buf; // contains internal graphic buffer(s) called draw buffer(s)
    const board_res_desc_t *brd = bsp_board_get_description();

    void *buf1 = NULL;
    void *buf2 = NULL;
    int buffer_size;
#if CONFIG_LCD_AVOID_TEAR
    buffer_size = brd->LCD_WIDTH * brd->LCD_HEIGHT;
    bsp_lcd_get_frame_buffer(&buf1, &buf2);
#else
    buffer_size = brd->LCD_WIDTH * LV_PORT_BUFFER_HEIGHT;
    buf1 = heap_caps_malloc(buffer_size * sizeof(lv_color_t), LV_PORT_BUFFER_MALLOC);
    assert(buf1);
#endif
    // initialize LVGL draw buffers
    lv_disp_draw_buf_init(&disp_buf, buf1, buf2, buffer_size);

    lv_disp_drv_init(&disp_drv);
    disp_drv.hor_res = brd->LCD_WIDTH;
    disp_drv.ver_res = brd->LCD_HEIGHT;
    disp_drv.flush_cb = disp_flush;
    disp_drv.draw_buf = &disp_buf;
#if CONFIG_LCD_LVGL_FULL_REFRESH
    disp_drv.full_refresh = 1;
#elif CONFIG_LCD_LVGL_DIRECT_MODE
    disp_drv.direct_mode = 1;
#endif

    /* Use lcd_trans_done_cb to inform the graphics library that flush already done */
    bsp_lcd_set_cb(lv_port_flush_ready, NULL);

#if CONFIG_LCD_LVGL_DIRECT_MODE
    bsp_lcd_flush_is_last_register(lv_port_flush_is_last);
    bsp_lcd_direct_mode_register(lv_port_direct_mode_copy);
#endif

    lv_disp_drv_register(&disp_drv);
}

/**
 * @brief Initialize input device for LVGL.
 *
 * @return esp_err_t
 */
static void lv_port_indev_init(void)
{
    /**
     * Here you will find example implementation of input devices supported by LittelvGL:
     *  - Touchpad
     *  - Mouse (with cursor support)
     *  - Keypad (supports GUI usage only with key)
     *  - Encoder (supports GUI usage only with: left, right, push)
     *  - Button (external buttons to press points on the screen)
     *
     *  The `..._read()` function are only examples.
     *  You should shape them according to your hardware
     */
    static lv_indev_drv_t indev_drv_tp;
    static lv_indev_drv_t indev_drv_btn;

    /* Initialize your touchpad if you have */
    const board_res_desc_t *brd = bsp_board_get_description();
    if (brd->BSP_INDEV_IS_TP) {
        ESP_LOGI(TAG, "Add TP input device to LVGL");
        lv_indev_drv_init(&indev_drv_tp);
        indev_drv_tp.type = LV_INDEV_TYPE_POINTER;
        indev_drv_tp.read_cb = touchpad_read;
        indev_touchpad = lv_indev_drv_register(&indev_drv_tp);

    } else {
        ESP_LOGI(TAG, "Add KEYPAD input device to LVGL");
        lv_indev_drv_init(&indev_drv_btn);
        indev_drv_btn.type = LV_INDEV_TYPE_KEYPAD;
        indev_drv_btn.read_cb = button_read;
        indev_button = lv_indev_drv_register(&indev_drv_btn);
    }

#if CONFIG_LV_PORT_SHOW_MOUSE_CURSOR
    LV_IMG_DECLARE(mouse_cursor_icon)
    lv_obj_t *cursor_obj = lv_img_create(lv_scr_act());  /*Create an image object for the cursor */
    lv_img_set_src(cursor_obj, &mouse_cursor_icon);           /*Set the image source*/
    lv_indev_set_cursor(indev_touchpad, cursor_obj);             /*Connect the image  object to the driver*/
#endif
}

/**
 * @brief Task to generate ticks for LVGL.
 *
 * @param pvParam Not used.
 */
static void lv_tick_inc_cb(void *data)
{
    uint32_t tick_inc_period_ms = *((uint32_t *) data);

    lv_tick_inc(tick_inc_period_ms);
}

/**
 * @brief Create tick task for LVGL.
 *
 * @return esp_err_t
 */
static esp_err_t lv_port_tick_init(void)
{
    static const uint32_t tick_inc_period_ms = 2;
    const esp_timer_create_args_t periodic_timer_args = {
        .callback = lv_tick_inc_cb,
        .name = "",     /* name is optional, but may help identify the timer when debugging */
        .arg = &tick_inc_period_ms,
        .dispatch_method = ESP_TIMER_TASK,
        .skip_unhandled_events = true,
    };

    esp_timer_handle_t periodic_timer;
    ESP_ERROR_CHECK(esp_timer_create(&periodic_timer_args, &periodic_timer));

    /* The timer has been created but is not running yet. Start the timer now */
    ESP_ERROR_CHECK(esp_timer_start_periodic(periodic_timer, tick_inc_period_ms * 1000));

    return ESP_OK;
}

#if CONFIG_LCD_LVGL_DIRECT_MODE
/**
 * @brief Copy dirty area from last frame to current frame.
 * @note  It's useful only when enable lvgl direct-mode, and should be called behind the end of flushing in lvgl.
 *
 */
static void lv_port_direct_mode_copy(void)
{
    lv_disp_t *disp_refr = _lv_refr_get_disp_refreshing();

    uint8_t *buf_act = disp_refr->driver->draw_buf->buf_act;
    uint8_t *buf1 = disp_refr->driver->draw_buf->buf1;
    uint8_t *buf2 = disp_refr->driver->draw_buf->buf2;
    int h_res = disp_refr->driver->hor_res;
    int v_res = disp_refr->driver->ver_res;

    uint8_t *fb_from = buf_act;
    uint8_t *fb_to = (fb_from == buf1) ? buf2 : buf1;

    int32_t i;
    lv_coord_t x_start, x_end, y_start, y_end;
    uint32_t copy_bytes_per_line;
    uint32_t bytes_to_flush;
    uint32_t bytes_per_line = h_res * 2;
    uint8_t *from, *to;
    uint8_t *flush_ptr;
    // ESP_LOGI(TAG, "----- Area list ----");
    for(i = 0; i < disp_refr->inv_p; i++) {
        /*Refresh the unjoined areas*/
        if(disp_refr->inv_area_joined[i] == 0) {
            x_start = disp_refr->inv_areas[i].x1;
            x_end = disp_refr->inv_areas[i].x2 + 1;
            y_start = disp_refr->inv_areas[i].y1;
            y_end = disp_refr->inv_areas[i].y2 + 1;

            copy_bytes_per_line= (x_end - x_start) * 2;
            from = fb_from + (y_start * h_res + x_start) * 2;
            to = fb_to + (y_start * h_res + x_start) * 2;
            for (int y = y_start; y < y_end; y++) {
                memcpy(to, from, copy_bytes_per_line);
                from += bytes_per_line;
                to += bytes_per_line;
            }
            bytes_to_flush = (y_end - y_start) * bytes_per_line;
            flush_ptr = fb_to + y_start * bytes_per_line;

            Cache_WriteBack_Addr((uint32_t)(flush_ptr), bytes_to_flush);
        }
    }
}
#endif

/**
 * @brief Task to draw and flush for LVGL.
 *
 * @param args Not used.
 */
static void lvgl_task(void *args)
{
    for (;;) {
        xSemaphoreTake(lvgl_mutex, portMAX_DELAY);
#if !CONFIG_LCD_AVOID_TEAR
        if (!rgb_test_is_active()) {
            lv_task_handler();
        }
#else
        lv_task_handler();
#endif
        xSemaphoreGive(lvgl_mutex);
        vTaskDelay(pdMS_TO_TICKS(LV_PORT_TASK_DELAY_MS));
    }
}
