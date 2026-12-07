/**
 * ui.c —— LVGL 表盘：径向风表盘 + 60 刻度 + 时/分/秒针 + 日期
 *
 * 依赖 esp_lvgl_port（已封装 LVGL 任务、tick 与 DMA 刷新）。
 * 注意：初始化后 LVGL 接管 ST7789，lcd 组件里的直绘接口不再叠加使用。
 */

#include "ui.h"

#include "sdkconfig.h"
#include "app_config.h"
#include "lcd_st7789.h"

#include "esp_heap_caps.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_log.h"
#include "esp_lvgl_port.h"
#include "lvgl.h"

#include <math.h>
#include <stdio.h>

static const char *TAG = "ui";

/* 由 heart_img.c 提供（22x22 红/黄/绿心形 + alpha，颜色已烘进像素） */
extern const lv_img_dsc_t heart_red_icon;
extern const lv_img_dsc_t heart_yellow_icon;
extern const lv_img_dsc_t heart_green_icon;

static bool s_inited;
static lv_obj_t *s_meter;
static lv_meter_indicator_t *s_needle_h;
static lv_meter_indicator_t *s_needle_m;
static lv_meter_indicator_t *s_needle_s;
static lv_obj_t *s_date;
static lv_obj_t *s_weekday;
static lv_obj_t *s_status;
static lv_obj_t *s_heart;
static int s_heart_mode = -1; /* 0 隐藏 1 红常亮 2 黄呼吸 3 绿常亮 */

#define DIAL_SIZE 224
#define DIAL_OFF_Y (-4)

/* ---- 左上角心形指示灯 ---- */
static void heart_opa_anim_cb(void *var, int32_t v)
{
    lv_obj_set_style_opa((lv_obj_t *)var, (lv_opa_t)v, 0);
}

static int heart_mode_for(int hour, int minute)
{
    int t = hour * 60 + minute;
    if (t >= 480 && t < 710) {
        return 1; /* 08:00-11:50 红常亮 */
    }
    if (t >= 710 && t < 720) {
        return 2; /* 11:50-12:00 黄呼吸 */
    }
    if (t >= 720 && t < 805) {
        return 3; /* 12:00-13:25 绿常亮 */
    }
    if (t >= 805 && t < 810) {
        return 2; /* 13:25-13:30 黄呼吸 */
    }
    if (t >= 810 && t < 1050) {
        return 1; /* 13:30-17:30 红常亮 */
    }
    return 0;
}

static void heart_apply(int mode)
{
    if (mode == s_heart_mode) {
        return;
    }
    s_heart_mode = mode;
    lv_anim_del(s_heart, heart_opa_anim_cb);
    if (mode == 0) {
        lv_obj_add_flag(s_heart, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    lv_obj_clear_flag(s_heart, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_style_opa(s_heart, LV_OPA_COVER, 0);
    if (mode == 1) {
        lv_img_set_src(s_heart, &heart_red_icon);
    } else if (mode == 3) {
        lv_img_set_src(s_heart, &heart_green_icon);
    } else {
        lv_img_set_src(s_heart, &heart_yellow_icon);
    }
    /* 红/黄/绿都呼吸：透明度 100% <-> 15%，1.2s 一次 */
    {
        lv_anim_t a;
        lv_anim_init(&a);
        lv_anim_set_var(&a, s_heart);
        lv_anim_set_exec_cb(&a, heart_opa_anim_cb);
        lv_anim_set_values(&a, LV_OPA_COVER, 40);
        lv_anim_set_time(&a, 1200);
        lv_anim_set_playback_time(&a, 1200);
        lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
        lv_anim_set_path_cb(&a, lv_anim_path_ease_in_out);
        lv_anim_start(&a);
    }
}

/* ---- 自定义显示驱动：面板硬件反相（INVOFF 无效），刷屏时软件反相补偿 ---- */
static lv_disp_draw_buf_t s_draw_buf;
static lv_disp_drv_t s_disp_drv;
static lv_color_t *s_buf1;
static lv_color_t *s_buf2;

static bool ui_color_done_cb(esp_lcd_panel_io_handle_t io, esp_lcd_panel_io_event_data_t *edata, void *user_ctx)
{
    (void)io;
    (void)edata;
    lv_disp_flush_ready((lv_disp_drv_t *)user_ctx);
    return false;
}

static void ui_flush_cb(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *px_map)
{
    (void)drv;
    int n = (area->x2 - area->x1 + 1) * (area->y2 - area->y1 + 1);
    for (int i = 0; i < n; i++) {
        px_map[i].full = (uint16_t)(~px_map[i].full);
    }
    esp_lcd_panel_draw_bitmap(lcd_st7789_get_panel(), area->x1, area->y1, area->x2 + 1, area->y2 + 1,
                              px_map);
}

static void make_dial(void)
{
    lv_obj_t *scr = lv_scr_act();
    lv_obj_set_style_bg_color(scr, lv_color_hex(0x04060d), 0);

    /* 外圈光晕 */
    lv_obj_t *glow = lv_obj_create(scr);
    lv_obj_remove_style_all(glow);
    lv_obj_set_size(glow, DIAL_SIZE + 12, DIAL_SIZE + 12);
    lv_obj_align(glow, LV_ALIGN_CENTER, 0, DIAL_OFF_Y);
    lv_obj_set_style_radius(glow, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(glow, 1, 0);
    lv_obj_set_style_border_color(glow, lv_color_hex(0x2a4a86), 0);
    lv_obj_set_style_border_opa(glow, LV_OPA_50, 0);

    /* 表盘底：竖向渐变 + 蓝色描边 + 阴影 */
    lv_obj_t *dial = lv_obj_create(scr);
    lv_obj_remove_style_all(dial);
    lv_obj_set_size(dial, DIAL_SIZE, DIAL_SIZE);
    lv_obj_align(dial, LV_ALIGN_CENTER, 0, DIAL_OFF_Y);
    lv_obj_set_style_radius(dial, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(dial, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(dial, lv_color_hex(0x0f1b36), 0);
    lv_obj_set_style_bg_grad_color(dial, lv_color_hex(0x04060d), 0);
    lv_obj_set_style_bg_grad_dir(dial, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_border_width(dial, 2, 0);
    lv_obj_set_style_border_color(dial, lv_color_hex(0x2f6bff), 0);
    lv_obj_set_style_border_opa(dial, LV_OPA_40, 0);
    lv_obj_clear_flag(dial, LV_OBJ_FLAG_SCROLLABLE);

    /* 刻度 + 指针（lv_meter 自带抗锯齿圆弧与刻度） */
    s_meter = lv_meter_create(scr);
    lv_obj_remove_style_all(s_meter);
    lv_obj_set_size(s_meter, DIAL_SIZE, DIAL_SIZE);
    lv_obj_align(s_meter, LV_ALIGN_CENTER, 0, DIAL_OFF_Y);
    lv_obj_set_style_bg_opa(s_meter, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(s_meter, 0, 0);
    lv_obj_clear_flag(s_meter, LV_OBJ_FLAG_SCROLLABLE);

    lv_meter_scale_t *scale = lv_meter_add_scale(s_meter);
    lv_meter_set_scale_ticks(s_meter, scale, 60, 1, 7, lv_color_hex(0x26365c));
    /* 主刻度关掉：LVGL 主刻度会强制带数字（0/5/10…55），与罗马数字重叠 */
    lv_meter_set_scale_major_ticks(s_meter, scale, 0, 0, 0, lv_color_hex(0xc8d6ff), 0);
    lv_meter_set_scale_range(s_meter, scale, 0, 60, 360, 270);

    s_needle_h = lv_meter_add_needle_line(s_meter, scale, 6, lv_color_hex(0xeaf1ff), -62);
    s_needle_m = lv_meter_add_needle_line(s_meter, scale, 3, lv_color_hex(0xeaf1ff), -40);
    s_needle_s = lv_meter_add_needle_line(s_meter, scale, 2, lv_color_hex(0xff5a3c), -32);

    /* 罗马数字时标：放在刻度内侧（半径 88），避免与指针相撞 */
    static const char *k_roman[12] = {"XII", "I",  "II",  "III", "IV", "V",
                                      "VI",  "VII", "VIII", "IX", "X",  "XI"};
    for (int i = 0; i < 12; i++) {
        lv_obj_t *lbl = lv_label_create(scr);
        lv_obj_set_style_text_font(lbl, &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(lbl, lv_color_hex(0x9fb3d9), 0);
        lv_label_set_text(lbl, k_roman[i]);
        float a = (float)i * 30.0f * 3.14159265f / 180.0f;
        int dx = (int)(sinf(a) * 88.0f);
        int dy = (int)(-cosf(a) * 88.0f);
        lv_obj_align(lbl, LV_ALIGN_CENTER, dx, DIAL_OFF_Y + dy);
    }

    /* 12/3/6/9 位置加强刻度（手动画 4 条：LVGL 主刻度会强制带数字） */
    const int cx = LCD_H_RES / 2;
    const int cy = LCD_V_RES / 2 + DIAL_OFF_Y;
    const int r_out = 112, r_in = 96, len = r_out - r_in, th = 6;
    const int px[4] = {cx - th / 2, cx - th / 2, cx + r_in, cx - r_out};
    const int py[4] = {cy - r_out, cy + r_in, cy - th / 2, cy - th / 2};
    const int pw[4] = {th, th, len, len};
    const int ph[4] = {len, len, th, th};
    for (int i = 0; i < 4; i++) {
        lv_obj_t *t = lv_obj_create(scr);
        lv_obj_remove_style_all(t);
        lv_obj_set_size(t, pw[i], ph[i]);
        lv_obj_set_pos(t, px[i], py[i]);
        lv_obj_set_style_radius(t, 1, 0);
        lv_obj_set_style_bg_opa(t, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(t, lv_color_hex(0x26365c), 0);
        lv_obj_clear_flag(t, LV_OBJ_FLAG_SCROLLABLE);
    }

    /* 中心帽 */
    lv_obj_t *cap = lv_obj_create(scr);
    lv_obj_remove_style_all(cap);
    lv_obj_set_size(cap, 14, 14);
    lv_obj_align(cap, LV_ALIGN_CENTER, 0, DIAL_OFF_Y);
    lv_obj_set_style_radius(cap, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(cap, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(cap, lv_color_hex(0xff5a3c), 0);

    /* 日期 / 星期 */
    s_date = lv_label_create(scr);
    lv_obj_set_style_text_font(s_date, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(s_date, lv_color_hex(0x9fb3d9), 0);
    lv_label_set_text(s_date, "--/--");
    lv_obj_align(s_date, LV_ALIGN_CENTER, 0, DIAL_OFF_Y + 42);

    s_weekday = lv_label_create(scr);
    lv_obj_set_style_text_font(s_weekday, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(s_weekday, lv_color_hex(0x6f86b8), 0);
    lv_label_set_text(s_weekday, "");
    lv_obj_align(s_weekday, LV_ALIGN_CENTER, 0, DIAL_OFF_Y + 64);

    /* 状态行：MQTT 推送的服务器状态（表盘下方空白处） */
    s_status = lv_label_create(scr);
    lv_obj_set_style_text_font(s_status, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(s_status, lv_color_hex(0x58d6ff), 0);
    lv_obj_set_width(s_status, LCD_H_RES - 16);
    lv_obj_set_style_text_align(s_status, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(s_status, LV_LABEL_LONG_DOT);
    lv_label_set_text(s_status, "MQTT --");
    lv_obj_align(s_status, LV_ALIGN_CENTER, 0, 124);

    /* 左上角心形指示灯：默认隐藏，不占表盘布局；右移下移避开屏幕黑边 */
    s_heart = lv_img_create(scr);
    lv_img_set_src(s_heart, &heart_red_icon);
    lv_obj_set_pos(s_heart, 18, 12);
    lv_obj_add_flag(s_heart, LV_OBJ_FLAG_HIDDEN);
    s_heart_mode = 0;
}

esp_err_t ui_watch_init(void)
{
    if (s_inited) {
        return ESP_OK;
    }

    esp_err_t err = lcd_st7789_ensure_init();
    if (err != ESP_OK) {
        return err;
    }

    const lvgl_port_cfg_t port_cfg = ESP_LVGL_PORT_INIT_CONFIG();
    err = lvgl_port_init(&port_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "lvgl_port_init: %s", esp_err_to_name(err));
        return err;
    }

    /* 自定义显示驱动：这块 ST7789 面板硬件反相且 INVOFF 无效，刷屏前软件取反 */
    if (s_buf1 == NULL) {
        size_t buf_px = LCD_H_RES * 40;
        s_buf1 = heap_caps_malloc(buf_px * sizeof(lv_color_t), MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
        s_buf2 = heap_caps_malloc(buf_px * sizeof(lv_color_t), MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
        if (s_buf1 == NULL || s_buf2 == NULL) {
            ESP_LOGE(TAG, "display buffer alloc failed");
            return ESP_ERR_NO_MEM;
        }
        lv_disp_draw_buf_init(&s_draw_buf, s_buf1, s_buf2, buf_px);

        lv_disp_drv_init(&s_disp_drv);
        s_disp_drv.hor_res = LCD_H_RES;
        s_disp_drv.ver_res = LCD_V_RES;
        s_disp_drv.flush_cb = ui_flush_cb;
        s_disp_drv.draw_buf = &s_draw_buf;
        lv_disp_drv_register(&s_disp_drv);

        const esp_lcd_panel_io_callbacks_t cbs = {
            .on_color_trans_done = ui_color_done_cb,
        };
        esp_lcd_panel_io_register_event_callbacks(lcd_st7789_get_panel_io(), &cbs, &s_disp_drv);
    }

    if (lvgl_port_lock(0)) {
        make_dial();
        lvgl_port_unlock();
    }

    s_inited = true;
    ESP_LOGI(TAG, "LVGL watch UI ready (%dx%d, buffer %d px)", LCD_H_RES, LCD_V_RES, LCD_H_RES * 40);
    return ESP_OK;
}

void ui_watch_update(int hour, int minute, int second, int month, int day, int dow, bool time_known)
{
    if (!s_inited) {
        return;
    }
    if (!lvgl_port_lock(200)) {
        return;
    }

    int hour_val = (hour % 12) * 5 + minute / 12;
    lv_meter_set_indicator_value(s_meter, s_needle_h, hour_val);
    lv_meter_set_indicator_value(s_meter, s_needle_m, minute);
    lv_meter_set_indicator_value(s_meter, s_needle_s, second);

    if (time_known) {
        char buf[16];
        snprintf(buf, sizeof(buf), "%02d-%02d", month, day);
        lv_label_set_text(s_date, buf);
        lv_obj_set_style_text_color(s_date, lv_color_hex(0x9fb3d9), 0);
        static const char *DOW[7] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
        lv_label_set_text(s_weekday, (dow >= 0 && dow <= 6) ? DOW[dow] : "");
    } else {
        lv_label_set_text(s_date, "SYNC");
        lv_obj_set_style_text_color(s_date, lv_color_hex(0xffb040), 0);
        lv_label_set_text(s_weekday, "");
    }

    heart_apply(time_known ? heart_mode_for(hour, minute) : 0);

    lvgl_port_unlock();
}

void ui_watch_set_status(const char *text)
{
    if (!s_inited || !text) {
        return;
    }
    if (!lvgl_port_lock(200)) {
        return;
    }
    lv_label_set_text(s_status, text);
    lvgl_port_unlock();
}

void ui_watch_redraw_all(void)
{
    if (!s_inited) {
        return;
    }
    if (!lvgl_port_lock(200)) {
        return;
    }
    lv_obj_invalidate(lv_scr_act());
    lvgl_port_unlock();
}
