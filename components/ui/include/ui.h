/**
 * ui.h —— LVGL 表盘 UI（依赖 esp_lvgl_port + lvgl）
 */
#pragma once

#include <stdbool.h>

#include "esp_err.h"

/** 初始化 LVGL 端口并创建表盘（首次调用会接管 ST7789；需 CONFIG_DEMO_WATCH）。 */
esp_err_t ui_watch_init(void);

/** 更新表盘时间与日期（会加 LVGL 锁，可在任务中周期调用）。 */
void ui_watch_update(int hour, int minute, int second, int month, int day, int dow, bool time_known);

/** 更新表盘底部状态行（MQTT 服务器状态）。 */
void ui_watch_set_status(const char *text);

/** 整屏重绘表盘（从直绘页面切回表盘时清除残留）。 */
void ui_watch_redraw_all(void);
