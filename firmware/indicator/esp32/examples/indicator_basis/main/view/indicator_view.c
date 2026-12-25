#include "indicator_view.h"
#include "indicator_wifi.h"

#include "ui.h"
#include "ui_helpers.h"
#include "indicator_util.h"
#include "indicator_time.h"
#include "indicator_home_view.h"
#include "indicator_alarm_view.h"
#include "indicator_history.h"
#include "indicator_weather_view.h"
#include "indicator_indoor_view.h"
#include "indicator_host_view.h"
#include "indicator_outdoor_view.h"
#include "indicator_settings_view.h"

#include "esp_app_desc.h"
#include "esp_wifi.h"
#include "lv_port.h"
#include <time.h>




// 把后台事件接到具体的 LVGL 页面，同时把点击、扫描和设置请求发回后台。
// 想跟踪一条读数如何上屏，可以从文件末尾的 __view_event_handler 入手。
static const char *TAG = "view";

static void clock_update(bool time_format_24)
{
    time_t now = time(NULL);
    struct tm local_time;
    const struct tm *local = indicator_time_display_ready() ? localtime_r(&now, &local_time) : NULL;
    indicator_home_view_update_clock(local, time_format_24);
}

/*****************************************************************/
// sensor chart
/*****************************************************************/

typedef struct sensor_chart_display
{
    lv_color_t color;
    
    char name[32];
    char units[32];
    struct view_data_sensor_history_data *p_info;
} sensor_chart_display_t;

static char date_hour[24][6] = { };
static char date_day[7][6] = { };
static uint16_t sensor_data_resolution = 0;
static uint16_t sensor_data_multiple = 1;

static void event_chart_week_cb(lv_event_t * e)
{
    lv_event_code_t code = lv_event_get_code(e);
    lv_obj_t * obj = lv_event_get_target(e);
    if(code == LV_EVENT_PRESSED || code == LV_EVENT_RELEASED) {
        lv_obj_invalidate(obj); /*To make the value boxes visible*/
    }
    else if(code == LV_EVENT_DRAW_PART_BEGIN) {
        lv_obj_draw_part_dsc_t * dsc = lv_event_get_param(e);
        /*Set the markers' text*/
        if(dsc->part == LV_PART_TICKS && dsc->id == LV_CHART_AXIS_PRIMARY_X) {
            lv_snprintf(dsc->text, dsc->text_length, "%s", (char *)&date_day[dsc->value][0]);
        } else if(dsc->part == LV_PART_ITEMS) {

            const lv_chart_series_t * ser = dsc->sub_part_ptr;

            if(lv_chart_get_type(obj) == LV_CHART_TYPE_LINE) {
                dsc->rect_dsc->outline_color = lv_color_white();
                dsc->rect_dsc->outline_width = 2;
            }
            else {
                dsc->rect_dsc->shadow_color = ser->color;
                dsc->rect_dsc->shadow_width = 15;
                dsc->rect_dsc->shadow_spread = 0;
            }

            char buf[8];
            snprintf(buf, sizeof(buf), "%.*f", sensor_data_resolution, (float)dsc->value / sensor_data_multiple);

            lv_point_t text_size;
            lv_txt_get_size(&text_size, buf,  &ui_font_font1, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);

            lv_area_t txt_area;

            txt_area.x1 = dsc->draw_area->x1 + lv_area_get_width(dsc->draw_area) / 2 - text_size.x / 2;
            txt_area.x2 = txt_area.x1 + text_size.x;
            txt_area.y2 = dsc->draw_area->y1 - LV_DPX(15);
            if( ser == ui_sensor_chart_week_series_low ) {
                txt_area.y2 += LV_DPX(70);
            }
            txt_area.y1 = txt_area.y2 - text_size.y;
            
            lv_draw_label_dsc_t label_dsc;
            lv_draw_label_dsc_init(&label_dsc);
            label_dsc.color = lv_color_white();
            label_dsc.font = &lv_font_montserrat_16;

            if(lv_chart_get_pressed_point(obj) == dsc->id) {
                    label_dsc.font = &lv_font_montserrat_20;
            } else {
                label_dsc.font = &lv_font_montserrat_16;
            }
            lv_draw_label(dsc->draw_ctx, &label_dsc, &txt_area,  buf, NULL);
        }
    }
}


static void event_chart_day_cb(lv_event_t * e)
{
    lv_event_code_t code = lv_event_get_code(e);
    lv_obj_t * obj = lv_event_get_target(e);
    if(code == LV_EVENT_PRESSED || code == LV_EVENT_RELEASED) {
        lv_obj_invalidate(obj); /*To make the value boxes visible*/
    }
    else if(code == LV_EVENT_DRAW_PART_BEGIN) {
        lv_obj_draw_part_dsc_t * dsc = lv_event_get_param(e);
        /*Set the markers' text*/
        if(dsc->part == LV_PART_TICKS && dsc->id == LV_CHART_AXIS_PRIMARY_X) {
            lv_snprintf(dsc->text, dsc->text_length, "%s", (char *)&date_hour[dsc->value][0]);
        } else if(dsc->part == LV_PART_ITEMS) {

            /*Add  a line mask that keeps the area below the line*/
            if(dsc->p1 && dsc->p2 ) {
                lv_draw_mask_line_param_t line_mask_param;
                lv_draw_mask_line_points_init(&line_mask_param, dsc->p1->x, dsc->p1->y, dsc->p2->x, dsc->p2->y,
                                                LV_DRAW_MASK_LINE_SIDE_BOTTOM);
                int16_t line_mask_id = lv_draw_mask_add(&line_mask_param, NULL);

                /*Add a fade effect: transparent bottom covering top*/
                lv_coord_t h = lv_obj_get_height(obj);
                lv_draw_mask_fade_param_t fade_mask_param;
                lv_draw_mask_fade_init(&fade_mask_param, &obj->coords, LV_OPA_COVER, obj->coords.y1 + h / 8, LV_OPA_TRANSP,
                                        obj->coords.y2);
                int16_t fade_mask_id = lv_draw_mask_add(&fade_mask_param, NULL);

                /*Draw a rectangle that will be affected by the mask*/
                lv_draw_rect_dsc_t draw_rect_dsc;
                lv_draw_rect_dsc_init(&draw_rect_dsc);
                draw_rect_dsc.bg_opa = LV_OPA_50;
                draw_rect_dsc.bg_color = dsc->line_dsc->color;

                lv_area_t obj_clip_area;
                _lv_area_intersect(&obj_clip_area, dsc->draw_ctx->clip_area, &obj->coords);
                const lv_area_t * clip_area_ori = dsc->draw_ctx->clip_area;
                dsc->draw_ctx->clip_area = &obj_clip_area;
                lv_area_t a;
                a.x1 = dsc->p1->x;
                a.x2 = dsc->p2->x - 1;
                a.y1 = LV_MIN(dsc->p1->y, dsc->p2->y);
                a.y2 = obj->coords.y2;
                lv_draw_rect(dsc->draw_ctx, &draw_rect_dsc, &a);
                dsc->draw_ctx->clip_area = clip_area_ori;
                /*Remove the masks*/
                lv_draw_mask_remove_id(line_mask_id);
                lv_draw_mask_remove_id(fade_mask_id);
            }


            const lv_chart_series_t * ser = dsc->sub_part_ptr;

            if(lv_chart_get_type(obj) == LV_CHART_TYPE_LINE) {
                dsc->rect_dsc->outline_color = lv_color_white();
                dsc->rect_dsc->outline_width = 2;
            }
            else {
                dsc->rect_dsc->shadow_color = ser->color;
                dsc->rect_dsc->shadow_width = 15;
                dsc->rect_dsc->shadow_spread = 0;
            }

            char buf[8];
            snprintf(buf, sizeof(buf), "%.*f", sensor_data_resolution, (float)dsc->value / sensor_data_multiple);

            lv_point_t text_size;
            lv_txt_get_size(&text_size, buf,  &ui_font_font1, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);

            lv_area_t txt_area;

            txt_area.x1 = dsc->draw_area->x1 + lv_area_get_width(dsc->draw_area) / 2 - text_size.x / 2;
            txt_area.x2 = txt_area.x1 + text_size.x;
            txt_area.y2 = dsc->draw_area->y1 - LV_DPX(15);
            txt_area.y1 = txt_area.y2 - text_size.y;
            
            lv_draw_label_dsc_t label_dsc;
            lv_draw_label_dsc_init(&label_dsc);
            label_dsc.color = lv_color_white();
            label_dsc.font = &lv_font_montserrat_16;

            if(lv_chart_get_pressed_point(obj) == dsc->id) {
                    label_dsc.font = &lv_font_montserrat_20;
            } else {
                label_dsc.font = &lv_font_montserrat_16;
            }
            lv_draw_label(dsc->draw_ctx, &label_dsc, &txt_area,  buf, NULL);
        }
    }
}

void sensor_chart_update(sensor_chart_display_t *p_display)
{
	int i = 0;
	struct view_data_sensor_history_data *p_info = p_display->p_info;

    sensor_data_resolution = p_info->resolution;
    sensor_data_multiple = pow(10, p_info->resolution);

    float diff = 0;
    float chart_day_min =0;
    float chart_day_max =0;
    float chart_week_min =0;
    float chart_week_max =0;

    diff = p_info->day_max - p_info->day_min;
    if( diff <= 2 ) {
        diff = 4;
    }
    chart_day_min = (p_info->day_min - diff / 2.0); // sub quad
    chart_day_max = (p_info->day_max + diff / 2.0); //add quad

    ESP_LOGI(TAG, "data max:%.1f, min:%.1f, char max:%.1f, min:%.1f ", p_info->day_max, p_info->day_min,chart_day_max,chart_day_min);

    diff = p_info->week_max - p_info->week_min;
    if( diff <= 2) {
        diff = 4;
    }
    chart_week_min = (p_info->week_min - diff / 2.0); // sub quad
    chart_week_max = (p_info->week_max + diff / 2.0); //add quad

	lv_label_set_text(ui_sensor_data_title,p_display->name);

	lv_chart_set_series_color(ui_sensor_chart_day, ui_sensor_chart_day_series, p_display->color);
	lv_chart_set_range(ui_sensor_chart_day, LV_CHART_AXIS_PRIMARY_Y, (lv_coord_t)chart_day_min * sensor_data_multiple, (lv_coord_t)chart_day_max * sensor_data_multiple);


	lv_chart_set_range(ui_sensor_chart_week, LV_CHART_AXIS_PRIMARY_Y,  (lv_coord_t)chart_week_min * sensor_data_multiple, (lv_coord_t)chart_week_max * sensor_data_multiple);
	lv_chart_set_series_color(ui_sensor_chart_week, ui_sensor_chart_week_series_low, p_display->color);
	lv_chart_set_series_color(ui_sensor_chart_week, ui_sensor_chart_week_series_hight, p_display->color);

    for(i = 0; i < 24; i++) {
    	if( p_info->data_day[i].valid ) {
    		lv_chart_set_value_by_id(ui_sensor_chart_day, ui_sensor_chart_day_series, i,  sensor_data_multiple * p_info->data_day[i].data );
    	} else {
    		lv_chart_set_value_by_id(ui_sensor_chart_day, ui_sensor_chart_day_series, i, LV_CHART_POINT_NONE);
    	}
    	struct tm timeinfo = { 0 };
    	localtime_r(&p_info->data_day[i].timestamp, &timeinfo);
    	lv_snprintf((char*)&date_hour[i][0], 6, "%02d:00", timeinfo.tm_hour);
    }

    for(i = 0; i < 7; i++) {

    	if( p_info->data_week[i].valid ) {
            lv_chart_set_value_by_id(ui_sensor_chart_week, ui_sensor_chart_week_series_hight, i,  sensor_data_multiple * p_info->data_week[i].max );
            lv_chart_set_value_by_id(ui_sensor_chart_week, ui_sensor_chart_week_series_low, i,  sensor_data_multiple * p_info->data_week[i].min );
    	} else {
    		lv_chart_set_value_by_id(ui_sensor_chart_week, ui_sensor_chart_week_series_hight, i, LV_CHART_POINT_NONE);
    		lv_chart_set_value_by_id(ui_sensor_chart_week, ui_sensor_chart_week_series_low, i, LV_CHART_POINT_NONE);
    	}

    	struct tm timeinfo = { 0 };
    	localtime_r(&p_info->data_week[i].timestamp, &timeinfo);

    	lv_snprintf((char*)&date_day[i][0], 6, "%02d/%02d",timeinfo.tm_mon + 1, timeinfo.tm_mday);
    }

    //change type color
   lv_disp_t *dispp = lv_disp_get_default();
   lv_theme_t *theme = lv_theme_default_init(dispp, p_display->color, lv_palette_main(LV_PALETTE_RED), true, LV_FONT_DEFAULT);
   lv_disp_set_theme(dispp, theme);

    lv_chart_refresh(ui_sensor_chart_day);
    lv_chart_refresh(ui_sensor_chart_week);
}

void sensor_chart_event_init(void)
{
    lv_chart_set_all_value(ui_sensor_chart_day, ui_sensor_chart_day_series, LV_CHART_POINT_NONE);
    lv_chart_set_all_value(ui_sensor_chart_week, ui_sensor_chart_week_series_low, LV_CHART_POINT_NONE);
    lv_chart_set_all_value(ui_sensor_chart_week, ui_sensor_chart_week_series_hight, LV_CHART_POINT_NONE);

    lv_obj_add_event_cb(ui_sensor_chart_day, event_chart_day_cb, LV_EVENT_ALL, NULL);
    lv_obj_add_event_cb(ui_sensor_chart_week, event_chart_week_cb, LV_EVENT_ALL, NULL);
}

/*****************************************************************/
// wifi config 
/*****************************************************************/
LV_IMG_DECLARE( ui_img_wifi_1_png);
LV_IMG_DECLARE( ui_img_wifi_2_png);
LV_IMG_DECLARE( ui_img_wifi_3_png);
LV_IMG_DECLARE( ui_img_lock_png);

static void wifi_list_init(void);

static lv_obj_t * ui_wifi_scan_wait;
static lv_timer_t *wifi_request_timer;
static int32_t pending_wifi_command;
static struct view_data_wifi_config pending_wifi_config;
static bool wifi_scan_pending;

static void flush_wifi_requests(lv_timer_t *timer)
{
    // 这里运行时已持有 LVGL 锁。队列满时由定时器重试，避免卡住同样需要这把锁的事件消费者。
    if (pending_wifi_command) {
        // 先把连接或忘记网络的请求放入队列，再放入待处理的扫描请求。
        bool joining = pending_wifi_command == VIEW_EVENT_WIFI_CONNECT;
        if (esp_event_post_to(view_event_handle, VIEW_EVENT_BASE, pending_wifi_command,
                              joining ? &pending_wifi_config : NULL,
                              joining ? sizeof(pending_wifi_config) : 0, 0) != ESP_OK) {
            return;
        }
        pending_wifi_command = 0;
        memset(&pending_wifi_config, 0, sizeof(pending_wifi_config));
    }
    if (wifi_scan_pending &&
        esp_event_post_to(view_event_handle, VIEW_EVENT_BASE, VIEW_EVENT_WIFI_LIST_REQ,
                          NULL, 0, 0) != ESP_OK) {
        return;
    }
    wifi_scan_pending = false;
    lv_timer_pause(timer);
}

static void submit_wifi_requests(void)
{
    lv_timer_resume(wifi_request_timer);
    flush_wifi_requests(wifi_request_timer);
}

static lv_obj_t * ui_wifi_list = NULL;
static lv_obj_t * ui_wifi_connecting;
static lv_obj_t * password_kb;
static lv_obj_t * ui_password_input;
static lv_obj_t * ui_wifi_connect_ret;

static char __g_cur_wifi_ssid[32];;

static uint8_t password_ready = false;

static void event_wifi_connect_cancel(lv_event_t * e)
{
    lv_event_code_t code = lv_event_get_code(e);
    lv_obj_t * ta = lv_event_get_target(e);
    if(code == LV_EVENT_CLICKED) {
    	if( ui_wifi_connecting != NULL) {
            lv_obj_del(ui_wifi_connecting);
             ui_wifi_connecting = NULL;
    	     lv_obj_clear_flag(lv_layer_top(), LV_OBJ_FLAG_CLICKABLE);
    	     lv_obj_set_style_bg_opa(lv_layer_top(), LV_OPA_TRANSP, 0);
    	}
        
      if( password_kb != NULL) {
            lv_obj_del(password_kb);
    	    password_kb = NULL;
      }
    }
}

static void event_wifi_connect_join(lv_event_t * e)
{
    lv_event_code_t code = lv_event_get_code(e);
    lv_obj_t * ta = lv_event_get_target(e);
    if(code == LV_EVENT_CLICKED && !pending_wifi_command && ui_wifi_connecting != NULL) {
        struct view_data_wifi_config cfg = {0};
        
        
        if( password_kb != NULL) {
            cfg.have_password = true;
            const char *password = lv_textarea_get_text(ui_password_input);
            strlcpy((char *)cfg.password, password, sizeof(cfg.password));
  
            ESP_LOGI(TAG, "lv_obj_del: password_kb");
            lv_obj_del(password_kb);
            password_kb = NULL;
        } else {
            cfg.have_password = false;
        }

        strlcpy(cfg.ssid, __g_cur_wifi_ssid, sizeof(cfg.ssid));
        lv_obj_t *dialog = ui_wifi_connecting;
        ui_wifi_connecting = NULL;
        lv_obj_del(dialog);
        lv_obj_clear_flag(lv_layer_top(), LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_bg_opa(lv_layer_top(), LV_OPA_TRANSP, 0);
        
        lv_obj_clear_flag( ui_wifi_scan_wait, LV_OBJ_FLAG_HIDDEN );
        if( ui_wifi_list ) {
            lv_obj_add_flag( ui_wifi_list, LV_OBJ_FLAG_HIDDEN );
        }
        //wifi_list_init();
        pending_wifi_config = cfg;
        pending_wifi_command = VIEW_EVENT_WIFI_CONNECT;
        wifi_scan_pending = false;
        submit_wifi_requests();
    }
}

static void event_wifi_password_input(lv_event_t * e)
{
    lv_event_code_t code = lv_event_get_code(e);
    lv_obj_t * ta = lv_event_get_target(e);
    if(code == LV_EVENT_VALUE_CHANGED) {
    	if( ui_wifi_connecting != NULL  &&  ta != NULL) {

    		lv_obj_t * join_btn=(lv_obj_t * )e->user_data;

    		const char *password = lv_textarea_get_text(ta);
    		if( password != NULL) {
    			if( (strlen(password) >= 8)  && !password_ready) {
    				password_ready=true;
    				lv_obj_add_flag( join_btn, LV_OBJ_FLAG_CLICKABLE );
    				lv_obj_set_style_text_color( lv_obj_get_child(join_btn, 0), lv_color_hex(0x529d53), LV_PART_MAIN | LV_STATE_DEFAULT );
    			}
    			if( (strlen(password) < 8)  && password_ready) {
    				password_ready=false;
    				lv_obj_clear_flag( join_btn, LV_OBJ_FLAG_CLICKABLE );
    				lv_obj_set_style_text_color( lv_obj_get_child(join_btn, 0), lv_color_hex(0xFFFFFF), LV_PART_MAIN | LV_STATE_DEFAULT );
    			}
    		}
    	}
    }
}

static void event_keyboard_ready(lv_event_t * e)
{
    if( password_ready == true) {
        lv_event_send((lv_obj_t * )e->user_data, LV_EVENT_CLICKED, NULL);
    }
}

static lv_obj_t * create_wifi_connecting(lv_obj_t * parent, const char *p_ssid, bool have_password)
{
	lv_obj_t * wifi_con = lv_obj_create(parent);
	lv_obj_set_width( wifi_con, 420);
	lv_obj_set_height( wifi_con, 420);
	lv_obj_set_x( wifi_con, 0 );
	lv_obj_set_y( wifi_con, 0 );
	lv_obj_set_align( wifi_con, LV_ALIGN_CENTER );
	lv_obj_clear_flag( wifi_con, LV_OBJ_FLAG_SCROLLABLE );    /// Flags


	lv_obj_t * wifi_connect_cancel = lv_btn_create(wifi_con);
	lv_obj_set_width( wifi_connect_cancel, 100);
	lv_obj_set_height( wifi_connect_cancel, 50);
    lv_obj_set_align( wifi_connect_cancel, LV_ALIGN_TOP_LEFT );
    lv_obj_set_style_bg_color(wifi_connect_cancel, lv_color_hex(0x292831), LV_PART_MAIN | LV_STATE_DEFAULT );
    lv_obj_set_style_bg_opa(wifi_connect_cancel, 255, LV_PART_MAIN| LV_STATE_DEFAULT);
    lv_obj_add_event_cb(wifi_connect_cancel, event_wifi_connect_cancel, LV_EVENT_CLICKED, NULL);

	lv_obj_t * wifi_connect_cancel_title = lv_label_create(wifi_connect_cancel);
    lv_obj_set_width( wifi_connect_cancel_title, LV_SIZE_CONTENT);  /// 1
    lv_obj_set_height( wifi_connect_cancel_title, LV_SIZE_CONTENT);   /// 1
    lv_label_set_text(wifi_connect_cancel_title,"Cancel");
    lv_obj_set_style_text_font(wifi_connect_cancel_title, &ui_font_font0, LV_PART_MAIN| LV_STATE_DEFAULT);


	lv_obj_t * wifi_connect_join = lv_btn_create(wifi_con);
	lv_obj_set_width( wifi_connect_join, 70);
	lv_obj_set_height( wifi_connect_join, 50);
    lv_obj_set_align( wifi_connect_join, LV_ALIGN_TOP_RIGHT );
    lv_obj_set_style_bg_color(wifi_connect_join, lv_color_hex(0x292831), LV_PART_MAIN | LV_STATE_DEFAULT );
    lv_obj_set_style_bg_opa(wifi_connect_join, 255, LV_PART_MAIN| LV_STATE_DEFAULT);
    lv_obj_add_event_cb(wifi_connect_join, event_wifi_connect_join, LV_EVENT_CLICKED, NULL);

	lv_obj_t * wifi_connect_join_title = lv_label_create(wifi_connect_join);
    lv_obj_set_width( wifi_connect_join_title, LV_SIZE_CONTENT);  /// 1
    lv_obj_set_height( wifi_connect_join_title, LV_SIZE_CONTENT);   /// 1
    lv_label_set_text(wifi_connect_join_title,"Join");
    lv_obj_set_style_text_font(wifi_connect_join_title, &ui_font_font0, LV_PART_MAIN| LV_STATE_DEFAULT);

    if( !have_password ){
    	lv_obj_set_style_text_color(wifi_connect_join_title, lv_color_hex(0x529d53), LV_PART_MAIN | LV_STATE_DEFAULT );
    } else {
    	lv_obj_clear_flag( wifi_connect_join, LV_OBJ_FLAG_CLICKABLE );
    }


	lv_obj_t * wifi_connect_ssid = lv_label_create(wifi_con);
    lv_obj_set_width( wifi_connect_ssid, LV_SIZE_CONTENT);  /// 1
    lv_obj_set_height( wifi_connect_ssid, LV_SIZE_CONTENT);   /// 1
    lv_obj_set_align( wifi_connect_ssid, LV_ALIGN_TOP_MID );
    lv_obj_set_y( wifi_connect_ssid, 50);

    lv_label_set_text_fmt( wifi_connect_ssid, "%s", p_ssid);
    lv_obj_set_style_text_font(wifi_connect_ssid, &ui_font_font1, LV_PART_MAIN| LV_STATE_DEFAULT);


    if( have_password ) {
		lv_obj_t * input_password_title = lv_label_create(wifi_con);
		lv_obj_set_width( input_password_title, LV_SIZE_CONTENT);  /// 1
		lv_obj_set_height( input_password_title, LV_SIZE_CONTENT);   /// 1
		lv_obj_set_align( input_password_title, LV_ALIGN_TOP_MID );
		lv_obj_set_y( input_password_title, 100);
		lv_obj_set_x( input_password_title, -80);

		lv_label_set_text_fmt( input_password_title, "Input password");
		//lv_obj_set_style_text_font(input_password_title, &ui_font_font0, LV_PART_MAIN| LV_STATE_DEFAULT);


		password_ready = false;

		ui_password_input = lv_textarea_create(wifi_con);
		lv_textarea_set_text(ui_password_input, "");
		//lv_textarea_set_password_mode(ui_password_input, true);  todo
		lv_textarea_set_one_line(ui_password_input, true);
		lv_obj_set_width(ui_password_input, lv_pct(80));
		lv_obj_set_align( ui_password_input, LV_ALIGN_TOP_MID );
		lv_obj_set_y( ui_password_input, 130);
		//lv_obj_set_x( ui_password_input, -80);
		lv_obj_set_style_bg_color(ui_password_input, lv_color_hex(0x6F6F6F), LV_PART_MAIN | LV_STATE_DEFAULT );
		lv_obj_set_style_bg_opa(ui_password_input, 255, LV_PART_MAIN| LV_STATE_DEFAULT);
		lv_obj_add_event_cb(ui_password_input, event_wifi_password_input, LV_EVENT_VALUE_CHANGED, (void*)wifi_connect_join);

		password_kb = lv_keyboard_create(parent);
		lv_keyboard_set_textarea(password_kb, ui_password_input);
        lv_keyboard_set_popovers(password_kb, true);
        lv_obj_add_event_cb(password_kb, event_keyboard_ready, LV_EVENT_READY, wifi_connect_join);
    }

	return wifi_con;
}

static void event_wifi_connect(lv_event_t * e)
{
    bool have_password=false;
    char *p_wifi_ssid="";

    lv_event_code_t code = lv_event_get_code(e);
    lv_obj_t * ta = lv_event_get_target(e);

    if(code == LV_EVENT_CLICKED) {
        if(lv_indev_get_type(lv_indev_get_act()) == LV_INDEV_TYPE_POINTER) {

        	// todo connect wifi
            if(ui_wifi_connecting == NULL) {
            	p_wifi_ssid= lv_list_get_btn_text(ui_wifi_list, ta);
                if( lv_obj_get_child_cnt(ta) > 2) {
                	have_password = true;
                }
                strncpy((char *)__g_cur_wifi_ssid, p_wifi_ssid, sizeof(__g_cur_wifi_ssid));
                lv_obj_add_flag(lv_layer_top(), LV_OBJ_FLAG_CLICKABLE);
                ui_wifi_connecting = create_wifi_connecting(lv_layer_top(), (const char *) p_wifi_ssid, have_password);
                lv_obj_set_style_bg_opa(lv_layer_top(), LV_OPA_50, 0);
                lv_obj_set_style_bg_color(lv_layer_top(), lv_palette_main(LV_PALETTE_GREY), 0);
            }
        }
    }
}


void timer_wifi_connect_ret_close(lv_timer_t * timer)
{
    if( ui_wifi_connect_ret != NULL) {
        lv_obj_del(ui_wifi_connect_ret);
        ui_wifi_connect_ret = NULL;
        lv_obj_clear_flag(lv_layer_top(), LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_bg_opa(lv_layer_top(), LV_OPA_TRANSP, 0);
    }
}

static void ui_wifi_connect_ret_init( struct view_data_wifi_connet_ret_msg *p_msg)
{
    ui_wifi_connect_ret = lv_obj_create(lv_layer_top());
	lv_obj_set_width( ui_wifi_connect_ret, 300);
	lv_obj_set_height( ui_wifi_connect_ret, 150);
	lv_obj_set_x( ui_wifi_connect_ret, 0 );
	lv_obj_set_y( ui_wifi_connect_ret, 0 );
	lv_obj_set_align( ui_wifi_connect_ret, LV_ALIGN_CENTER );
	lv_obj_clear_flag( ui_wifi_connect_ret, LV_OBJ_FLAG_SCROLLABLE );    /// Flags
    lv_obj_set_style_bg_color( ui_wifi_connect_ret, lv_palette_main(LV_PALETTE_GREY), 0);

    lv_obj_t * wifi_connect_ret_msg = lv_label_create(ui_wifi_connect_ret);
    lv_obj_set_width( wifi_connect_ret_msg, LV_SIZE_CONTENT);  /// 1
    lv_obj_set_height( wifi_connect_ret_msg, LV_SIZE_CONTENT);   /// 1
    lv_obj_set_align( wifi_connect_ret_msg, LV_ALIGN_CENTER );

    lv_label_set_text_fmt( wifi_connect_ret_msg, "%s", p_msg->msg);
    lv_obj_set_style_text_font(wifi_connect_ret_msg, &ui_font_font0, LV_PART_MAIN| LV_STATE_DEFAULT);

    lv_timer_t * timer = lv_timer_create(timer_wifi_connect_ret_close, 1500, NULL);
    lv_timer_set_repeat_count(timer, 1);
}

static void event_wifi_delete(lv_event_t * e)
{
    lv_event_code_t code = lv_event_get_code(e);
    lv_obj_t * ta = lv_event_get_target(e);
    if(code == LV_EVENT_CLICKED && !pending_wifi_command) {

        if( ui_wifi_connecting != NULL) {
            lv_obj_del(ui_wifi_connecting);
             ui_wifi_connecting = NULL;
    	     lv_obj_clear_flag(lv_layer_top(), LV_OBJ_FLAG_CLICKABLE);
    	     lv_obj_set_style_bg_opa(lv_layer_top(), LV_OPA_TRANSP, 0);
    	}

        lv_obj_clear_flag( ui_wifi_scan_wait, LV_OBJ_FLAG_HIDDEN );
        if( ui_wifi_list ) {
            lv_obj_add_flag( ui_wifi_list, LV_OBJ_FLAG_HIDDEN );
        }
        pending_wifi_command = VIEW_EVENT_WIFI_CFG_DELETE;
        wifi_scan_pending = true;
        submit_wifi_requests();
    }
}

static lv_obj_t * ui_wifi_details(lv_obj_t * parent, const char *p_ssid)
{
	lv_obj_t * wifi_con = lv_obj_create(parent);
	lv_obj_set_width( wifi_con, 300);
	lv_obj_set_height( wifi_con, 200);
	lv_obj_set_x( wifi_con, 0 );
	lv_obj_set_y( wifi_con, 0 );
	lv_obj_set_align( wifi_con, LV_ALIGN_CENTER );
	lv_obj_clear_flag( wifi_con, LV_OBJ_FLAG_SCROLLABLE );    /// Flags


	lv_obj_t * wifi_connect_cancel = lv_btn_create(wifi_con);
	lv_obj_set_width( wifi_connect_cancel, 100);
	lv_obj_set_height( wifi_connect_cancel, 50);
    lv_obj_set_align( wifi_connect_cancel, LV_ALIGN_BOTTOM_RIGHT );
    lv_obj_set_style_bg_color(wifi_connect_cancel, lv_color_hex(0x292831), LV_PART_MAIN | LV_STATE_DEFAULT );
    lv_obj_set_style_bg_opa(wifi_connect_cancel, 255, LV_PART_MAIN| LV_STATE_DEFAULT);
    lv_obj_add_event_cb(wifi_connect_cancel, event_wifi_connect_cancel, LV_EVENT_CLICKED, NULL);

	lv_obj_t * wifi_connect_cancel_title = lv_label_create(wifi_connect_cancel);
    lv_obj_set_width( wifi_connect_cancel_title, LV_SIZE_CONTENT);  /// 1
    lv_obj_set_height( wifi_connect_cancel_title, LV_SIZE_CONTENT);   /// 1
    lv_label_set_text(wifi_connect_cancel_title,"Cancel");
    lv_obj_set_style_text_font(wifi_connect_cancel_title, &ui_font_font0, LV_PART_MAIN| LV_STATE_DEFAULT);
    lv_obj_set_style_text_color( wifi_connect_cancel_title,  lv_color_hex(0x529d53), LV_PART_MAIN | LV_STATE_DEFAULT );

	lv_obj_t * wifi_connect_delete = lv_btn_create(wifi_con);
	lv_obj_set_width( wifi_connect_delete, 100);
	lv_obj_set_height( wifi_connect_delete, 50);
    lv_obj_set_align( wifi_connect_delete, LV_ALIGN_BOTTOM_LEFT );
    lv_obj_set_style_bg_color(wifi_connect_delete, lv_color_hex(0x292831), LV_PART_MAIN | LV_STATE_DEFAULT );
    lv_obj_set_style_bg_opa(wifi_connect_delete, 255, LV_PART_MAIN| LV_STATE_DEFAULT);
    lv_obj_add_event_cb(wifi_connect_delete, event_wifi_delete, LV_EVENT_CLICKED, NULL); //todo

	lv_obj_t * wifi_connect_delete_title = lv_label_create(wifi_connect_delete);
    lv_obj_set_width( wifi_connect_delete_title, LV_SIZE_CONTENT);  /// 1
    lv_obj_set_height( wifi_connect_delete_title, LV_SIZE_CONTENT);   /// 1
    lv_label_set_text(wifi_connect_delete_title,"Delete");
    lv_obj_set_style_text_font(wifi_connect_delete_title, &ui_font_font0, LV_PART_MAIN| LV_STATE_DEFAULT);
    lv_obj_set_style_text_color( wifi_connect_delete_title, lv_color_hex(0xff0000), LV_PART_MAIN | LV_STATE_DEFAULT );

    lv_obj_t * wifi_connect_ssid = lv_label_create(wifi_con);
    lv_obj_set_width( wifi_connect_ssid, LV_SIZE_CONTENT);  /// 1
    lv_obj_set_height( wifi_connect_ssid, LV_SIZE_CONTENT);   /// 1
    lv_obj_set_align( wifi_connect_ssid, LV_ALIGN_CENTER );
    lv_obj_set_y( wifi_connect_ssid, -20);

    lv_label_set_text_fmt( wifi_connect_ssid, "%s", p_ssid);
    lv_obj_set_style_text_font(wifi_connect_ssid, &ui_font_font0, LV_PART_MAIN| LV_STATE_DEFAULT);

    return wifi_con;
}


static void event_wifi_details(lv_event_t * e)
{
    char *p_wifi_ssid="";

    lv_event_code_t code = lv_event_get_code(e);
    lv_obj_t * ta = lv_event_get_target(e);
    if(code == LV_EVENT_CLICKED) {
        if(lv_indev_get_type(lv_indev_get_act()) == LV_INDEV_TYPE_POINTER) {


            if(ui_wifi_connecting == NULL) {
            	p_wifi_ssid= lv_list_get_btn_text(ui_wifi_list, ta);

                strncpy((char *)__g_cur_wifi_ssid, p_wifi_ssid, sizeof(__g_cur_wifi_ssid));
                lv_obj_add_flag(lv_layer_top(), LV_OBJ_FLAG_CLICKABLE);
                ui_wifi_connecting = ui_wifi_details(lv_layer_top(), (const char *) p_wifi_ssid);

                lv_obj_set_style_bg_opa(lv_layer_top(), LV_OPA_50, 0);
                lv_obj_set_style_bg_color(lv_layer_top(), lv_palette_main(LV_PALETTE_GREY), 0);
            }
        }
    }
}

static void create_wifi_item(lv_obj_t * parent, const char *p_ssid, bool have_password, int rssi, bool is_connect)
{
    lv_obj_t * btn = lv_btn_create(parent);
    lv_obj_set_width(btn, 380);
    lv_obj_set_height(btn, 50);
    lv_obj_set_align(btn, LV_ALIGN_CENTER );
    if(is_connect) {
    	lv_obj_set_style_bg_color(btn, lv_color_hex(0x529d53), LV_PART_MAIN | LV_STATE_DEFAULT );
        lv_obj_add_event_cb(btn, event_wifi_details, LV_EVENT_CLICKED, NULL);
    } else {
    	lv_obj_set_style_bg_color(btn, lv_color_hex(0x2c2c2c), LV_PART_MAIN | LV_STATE_DEFAULT );
        lv_obj_add_event_cb(btn, event_wifi_connect, LV_EVENT_CLICKED, NULL);
    }

    lv_obj_t * wifi_ssid = lv_label_create(btn);
    lv_label_set_text_fmt(wifi_ssid, "%s", p_ssid);
    lv_obj_set_width( wifi_ssid, LV_SIZE_CONTENT);
    lv_obj_set_height( wifi_ssid, LV_SIZE_CONTENT);
    lv_obj_set_align( wifi_ssid, LV_ALIGN_LEFT_MID );
    lv_obj_set_style_text_font(wifi_ssid, &ui_font_font0, LV_PART_MAIN| LV_STATE_DEFAULT);
    lv_obj_set_x( wifi_ssid, 10 );

    lv_obj_t *  wifi_rssi_icon= lv_img_create(btn);
    lv_obj_set_width( wifi_rssi_icon, LV_SIZE_CONTENT);  /// 22
    lv_obj_set_height( wifi_rssi_icon, LV_SIZE_CONTENT);
    lv_obj_set_align( wifi_rssi_icon, LV_ALIGN_RIGHT_MID );
    lv_obj_set_x( wifi_rssi_icon, -10 );


    switch (wifi_rssi_level_get(rssi)) {
		case 1:
			lv_img_set_src(wifi_rssi_icon, &ui_img_wifi_1_png);
			break;
		case 2:
			lv_img_set_src(wifi_rssi_icon, &ui_img_wifi_2_png);
			break;
		case 3:
			lv_img_set_src(wifi_rssi_icon, &ui_img_wifi_3_png);
			break;
		default:
			break;
	}

    if( have_password ) {
        lv_obj_t *  wifi_lock_icon= lv_img_create(btn);
        lv_img_set_src(wifi_lock_icon, &ui_img_lock_png);
        lv_obj_set_width( wifi_lock_icon, LV_SIZE_CONTENT);  /// 22
        lv_obj_set_height( wifi_lock_icon, LV_SIZE_CONTENT);
        lv_obj_set_align( wifi_lock_icon, LV_ALIGN_RIGHT_MID );
        lv_obj_set_x( wifi_lock_icon, -60 );
    }
}

static void wifi_list_init(void)
{
	if( ui_wifi_list != NULL){
        ESP_LOGI(TAG, "lv_obj_del: ui_wifi_list");
        //lv_obj_clean(ui_wifi_list);
        lv_obj_del(ui_wifi_list);
        ui_wifi_list=NULL;
	}
    ui_wifi_list = lv_list_create(ui_screen_wifi);
    lv_obj_set_style_pad_row(ui_wifi_list, 8, 0);

    lv_obj_set_align( ui_wifi_list, LV_ALIGN_CENTER );
    lv_obj_set_width( ui_wifi_list, 420);
    lv_obj_set_height( ui_wifi_list, 330);
    lv_obj_set_x( ui_wifi_list, 0 );
    lv_obj_set_y( ui_wifi_list, 35 );

    lv_obj_set_style_bg_color(ui_wifi_list, lv_color_hex(0x101418), LV_PART_MAIN | LV_STATE_DEFAULT );
    lv_obj_set_style_bg_grad_color(ui_wifi_list, lv_color_hex(0x101418), LV_PART_MAIN | LV_STATE_DEFAULT );
    lv_obj_set_style_border_color(ui_wifi_list, lv_color_hex(0x101418), LV_PART_MAIN | LV_STATE_DEFAULT );

    lv_obj_add_flag( ui_wifi_list, LV_OBJ_FLAG_HIDDEN );
}


void __ui_event_wifi_config( lv_event_t * e) {
    lv_event_code_t event_code = lv_event_get_code(e);lv_obj_t * target = lv_event_get_target(e);
    if( event_code == LV_EVENT_SCREEN_LOAD_START) {
        lv_obj_clear_flag( ui_wifi_scan_wait, LV_OBJ_FLAG_HIDDEN );
        if( ui_wifi_list ) {
            lv_obj_add_flag( ui_wifi_list, LV_OBJ_FLAG_HIDDEN );
        }
        wifi_scan_pending = true;
        submit_wifi_requests();
    }
}


void wifi_list_event_init(void)
{
    wifi_request_timer = lv_timer_create(flush_wifi_requests, 100, NULL);
    lv_timer_pause(wifi_request_timer);
    ui_wifi_scan_wait = lv_spinner_create(ui_screen_wifi, 1000, 60);
    lv_obj_set_size(ui_wifi_scan_wait, 50, 50);
    lv_obj_center(ui_wifi_scan_wait);
    lv_obj_add_event_cb(ui_screen_wifi, __ui_event_wifi_config, LV_EVENT_SCREEN_LOAD_START, NULL);
}

/***********************************************************************************************************/

static void __view_event_handler(void* handler_args, esp_event_base_t base, int32_t id, void* event_data)
{
    // 事件任务和绘图任务都会操作 LVGL 对象，因此必须使用同一把锁。
    lv_port_sem_take();
    switch (id)
    {
        case VIEW_EVENT_SCREEN_START: {
            uint8_t screen = *( uint8_t *)event_data;
            if( screen == SCREEN_WIFI_CONFIG) {
                lv_disp_load_scr( ui_screen_wifi);
            }
            break;
        }
        case VIEW_EVENT_TIME: {
            clock_update(event_data == NULL || *(const bool *)event_data);
            break;
        }
        case VIEW_EVENT_WEATHER:
            indicator_weather_view_update(event_data);
            break;
        case VIEW_EVENT_OUTDOOR_SAMPLE:
            // 同一份样本分别交给历史曲线、首页读数和 About 固件信息。
            indicator_history_record_outdoor(event_data);
            indicator_outdoor_view_update(event_data);
            indicator_settings_view_update_outdoor(&((const struct outdoor_sample *)event_data)->firmware);
            break;
        case VIEW_EVENT_HOST_STATUS:
            indicator_host_view_update(event_data);
            break;

        case VIEW_EVENT_TIME_CFG_UPDATE: {
            ESP_LOGI(TAG, "event: VIEW_EVENT_TIME_CFG_UPDATE");
            struct view_data_time_cfg *p_cfg = ( struct view_data_time_cfg *)event_data;
            
            if(  p_cfg->time_format_24 ) {
                lv_dropdown_set_selected(ui_time_format_cfg, 0);
            } else {
                lv_dropdown_set_selected(ui_time_format_cfg, 1);
            }

            if(  p_cfg->auto_update ) {
                lv_obj_add_state( ui_auto_update_cfg, LV_STATE_CHECKED);
                lv_obj_add_flag( ui_date_time, LV_OBJ_FLAG_HIDDEN );
            } else {
                lv_obj_clear_state( ui_auto_update_cfg, LV_STATE_CHECKED);
                lv_obj_clear_flag( ui_date_time, LV_OBJ_FLAG_HIDDEN );
            }
            

            struct tm *p_tm = localtime(&p_cfg->time);
            char buf[32];
            if( p_tm->tm_year+1900 > 1970 ) {
                lv_snprintf(buf, sizeof(buf), "%02d/%02d/%d", p_tm->tm_mday, p_tm->tm_mon +1, p_tm->tm_year+1900);
                lv_textarea_set_text(ui_date_cfg, buf);
            }

            lv_roller_set_selected(ui_hour_cfg, p_tm->tm_hour,LV_ANIM_OFF);
            lv_roller_set_selected(ui_min_cfg, p_tm->tm_min,LV_ANIM_OFF);
            lv_roller_set_selected(ui_sec_cfg, p_tm->tm_sec,LV_ANIM_OFF);

            if(  p_cfg->auto_update_zone ) {
                lv_obj_add_state( ui_zone_auto_update_cfg, LV_STATE_CHECKED);
                lv_obj_add_flag( ui_time_zone, LV_OBJ_FLAG_HIDDEN );
            } else {
                lv_obj_clear_state( ui_zone_auto_update_cfg, LV_STATE_CHECKED);
                lv_obj_clear_flag( ui_time_zone, LV_OBJ_FLAG_HIDDEN );
            }

            if(  p_cfg->zone >= 0) {
                lv_dropdown_set_selected(ui_time_zone_sign_cfg_, 0);
                lv_dropdown_set_selected(ui_time_zone_num_cfg, p_cfg->zone);
            } else {
                lv_dropdown_set_selected(ui_time_zone_sign_cfg_, 1);
                lv_dropdown_set_selected(ui_time_zone_num_cfg, 0 - p_cfg->zone);
            }

            if(  p_cfg->daylight ) {
                lv_obj_add_state( ui_daylight_cfg, LV_STATE_CHECKED);
            } else {
                lv_obj_clear_state( ui_daylight_cfg, LV_STATE_CHECKED);
            }
            break;
        }

        case VIEW_EVENT_DISPLAY_CFG: {
            ESP_LOGI(TAG, "event: VIEW_EVENT_DISPLAY_CFG");
            struct view_data_display *p_cfg = ( struct view_data_display *)event_data;
            
            lv_slider_set_value(ui_brighness_cfg, p_cfg->brightness, LV_ANIM_OFF);
            if( p_cfg->sleep_mode_en ) {
                lv_obj_clear_state( ui_screen_always_on_cfg, LV_STATE_CHECKED);
                lv_obj_clear_flag( ui_turn_off_after_time, LV_OBJ_FLAG_HIDDEN );
                char buf[32];
                lv_snprintf(buf, sizeof(buf), "%d", p_cfg->sleep_mode_time_min);
                lv_textarea_set_text(ui_turn_off_after_time_cfg, buf);
                //lv_label_set_text_fmt(ui_turn_off_after_time_cfg, "%"LV_PRIu32, p_cfg->sleep_mode_time_min);
            } else {
                lv_obj_add_state( ui_screen_always_on_cfg, LV_STATE_CHECKED);
                lv_obj_add_flag( ui_turn_off_after_time, LV_OBJ_FLAG_HIDDEN );
            }
            
            break;
        }

        case VIEW_EVENT_WIFI_ST: {
            ESP_LOGI(TAG, "event: VIEW_EVENT_WIFI_ST");
            struct view_data_wifi_st *p_st = ( struct view_data_wifi_st *)event_data;
            
            uint8_t *p_src =NULL;
            if ( p_st->is_connected ) {
                switch (wifi_rssi_level_get( p_st->rssi )) {
                    case 1:
                        p_src = &ui_img_wifi_1_png;
                        break;
                    case 2:
                        p_src = &ui_img_wifi_2_png;
                        break;
                    case 3:
                        p_src = &ui_img_wifi_3_png;
                        break;
                    default:
                        break;
                }
    
            } else {
                p_src = &ui_img_wifi_disconet_png;
            }

            lv_img_set_src(ui_wifi_st_1 , (void *)p_src);
            lv_img_set_src(ui_wifi_st_2 , (void *)p_src);
            lv_img_set_src(ui_wifi_st_3 , (void *)p_src);
            lv_img_set_src(ui_wifi_st_4 , (void *)p_src);
            lv_img_set_src(ui_wifi_st_5 , (void *)p_src);
            lv_img_set_src(ui_wifi_st_6 , (void *)p_src);
            lv_img_set_src(ui_wifi_st_7 , (void *)p_src);
            break;
        }
        case VIEW_EVENT_WIFI_LIST: {
            ESP_LOGI(TAG, "event: VIEW_DATA_WIFI_LIST");

            wifi_list_init(); // clear and init

            lv_obj_clear_flag( ui_wifi_list, LV_OBJ_FLAG_HIDDEN );
            lv_obj_add_flag( ui_wifi_scan_wait, LV_OBJ_FLAG_HIDDEN );

            if( event_data == NULL) {
                //lv_obj_add_flag( ui_wifi_scan_wait, LV_OBJ_FLAG_HIDDEN );
                break;
            }
            struct view_data_wifi_list *p_list = ( struct view_data_wifi_list *)event_data;
            bool have_password = true;
        
            if( p_list->is_connect) {
                create_wifi_item(ui_wifi_list,  p_list->connect.ssid, p_list->connect.auth_mode, p_list->connect.ssid, true);
            }
            for( int i = 0; i < p_list->cnt; i++ ) {
                ESP_LOGI(TAG, "ssid:%s, rssi:%d, auth mode:%d", p_list->aps[i].ssid, p_list->aps[i].rssi, p_list->aps[i].auth_mode);
                if( p_list->is_connect ) {
                    if( strcmp(p_list->aps[i].ssid, p_list->connect.ssid)  != 0) {
                        create_wifi_item(ui_wifi_list, p_list->aps[i].ssid, p_list->aps[i].auth_mode, p_list->aps[i].rssi, false);
                    }
                } else {
                    create_wifi_item(ui_wifi_list, p_list->aps[i].ssid, p_list->aps[i].auth_mode, p_list->aps[i].rssi, false);
                }
            }
            break;
        }
        case VIEW_EVENT_WIFI_CONNECT_RET: {
            ESP_LOGI(TAG, "event: VIEW_EVENT_WIFI_CONNECT_RET");
            
            lv_obj_t * cur_screen = lv_scr_act();
        
            if( cur_screen !=  ui_screen_wifi) {
                break;
            }
            struct view_data_wifi_connet_ret_msg  *p_data = ( struct view_data_wifi_connet_ret_msg *) event_data;

            // update wifi list
            wifi_scan_pending = true;
            submit_wifi_requests();

            // show connect result
            ui_wifi_connect_ret_init( p_data);

            break;
        }

        case VIEW_EVENT_SENSOR_DATA:
            indicator_history_record_indoor(event_data);
            indicator_indoor_view_update(event_data);
            break;
        case VIEW_EVENT_SENSOR_DATA_HISTORY: {
            ESP_LOGI(TAG, "event: VIEW_EVENT_SENSOR_DATA_HISTORY");
            struct view_data_sensor_history_data  *p_data = (struct view_data_sensor_history_data *) event_data;
            sensor_chart_display_t sensor_chart;

            switch (p_data->sensor_type)
            {
                case SENSOR_DATA_CO2: {
                    sensor_chart.color = lv_color_hex(0x529D53);
                    sensor_chart.p_info = p_data;
                    strcpy(sensor_chart.name, "CO2");
                    break;
                }
                case SENSOR_DATA_TVOC: {
                    sensor_chart.color = lv_color_hex(0xE06D3D);
                    sensor_chart.p_info = p_data;
                    strcpy(sensor_chart.name, "VOC Index");
                    break;
                }           
                case SENSOR_DATA_TEMP: {
                    sensor_chart.color = lv_color_hex(0xEEBF41);
                    sensor_chart.p_info = p_data;
                    strcpy(sensor_chart.name, "Temp");
                    break;
                }
                case SENSOR_DATA_HUMIDITY: {
                    sensor_chart.color = lv_color_hex(0x4EACE4);
                    sensor_chart.p_info = p_data;
                    strcpy(sensor_chart.name, "Humidity");
                    break;
                }
            default:
                break;
            }
            sensor_chart_update( &sensor_chart);

            break;
        }
        case VIEW_EVENT_SCREEN_CTRL: {
            bool  *p_st = (bool *) event_data;

            if ( *p_st == 1) {
                lv_obj_clear_flag(lv_layer_top(), LV_OBJ_FLAG_CLICKABLE);
    	        lv_obj_set_style_bg_opa(lv_layer_top(), LV_OPA_TRANSP, 0);
            } else {
                lv_obj_add_flag(lv_layer_top(), LV_OBJ_FLAG_CLICKABLE);
                lv_obj_set_style_bg_opa(lv_layer_top(), LV_OPA_COVER, 0);
                lv_obj_set_style_bg_color(lv_layer_top(), lv_color_black(), 0);
            }
            break;
        }
        case VIEW_EVENT_SHUTDOWN:
            indicator_alarm_view_shutdown();
            break;
        case VIEW_EVENT_FACTORY_RESET: {
            indicator_alarm_view_shutdown();
            ESP_LOGI(TAG, "event: VIEW_EVENT_FACTORY_RESET");
            lv_disp_load_scr(ui_screen_factory);
            break;
        }

        default:
            break;
    }
    lv_port_sem_give();
}



int indicator_view_init(void)
{
    ui_init();
    indicator_home_view_init();
    const esp_app_desc_t *firmware = esp_app_get_description();
    indicator_settings_view_init(firmware->version, firmware->date);
    lv_port_watch_screen(ui_screen_time, "home");
    lv_port_watch_screen(ui_screen_sensor, "indoor");
    lv_port_watch_screen(ui_screen_setting, "settings");
    lv_port_watch_screen(ui_screen_wifi, "wifi");
    clock_update(true);

    wifi_list_event_init();
    sensor_chart_event_init();

    int i  = 0;
    for( i = 0; i < VIEW_EVENT_ALL; i++ ) {
        ESP_ERROR_CHECK(esp_event_handler_instance_register_with(view_event_handle, 
                                                                VIEW_EVENT_BASE, i, 
                                                                __view_event_handler, NULL, NULL));
    }
}
