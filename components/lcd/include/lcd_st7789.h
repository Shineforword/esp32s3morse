#pragma once

#include <stdbool.h>

#include "esp_err.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"

/**
 * 确保 SPI + ST7789 已初始化（首次调用时完成；引脚见 app_config.h）。
 */
esp_err_t lcd_st7789_ensure_init(void);

/** 返回面板 IO 句柄（供 LVGL 等需要直接刷屏的组件使用；需先 ensure_init）。 */
esp_lcd_panel_io_handle_t lcd_st7789_get_panel_io(void);

/**
 * 清屏并在屏上居中绘制 "Hello World"（会先 ensure_init）。
 */
esp_err_t lcd_st7789_show_hello(void);

/** 全屏显示 tank 图（240×280 RGB565，会先 ensure_init）。 */
esp_err_t lcd_st7789_show_tank(void);

/**
 * 清屏并显示当前摩斯串与解码结果（会先 ensure_init）。
 * pattern / decoded 可为 NULL 或空串，空时屏上显示 "-"。
 */
esp_err_t lcd_st7789_show_morse_live(const char *pattern, const char *decoded);

/** 预览点/划时在屏上简短提示（会先 ensure_init）。 */
esp_err_t lcd_st7789_show_morse_preview(char sym_dot_or_dash);

/**
 * 绘制手表表盘：模拟时钟 + 日期。
 * hour 0~23、minute/second 0~59、month 1~12、day 1~31、dow 0=周日。
 * time_known=false 时日期位置显示 SYNC 提示（NTP 未同步）。
 */
esp_err_t lcd_st7789_show_watch(int hour, int minute, int second, int month, int day, int dow,
                                bool time_known);

esp_lcd_panel_handle_t lcd_st7789_get_panel(void);
