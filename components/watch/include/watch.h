/**
 * watch.h —— 手表/表盘：系统时间（NTP 或手动）→ ST7789 模拟表盘
 */
#pragma once

#include <stdbool.h>

/** 初始化：设置时区、启动 SNTP，并创建刷表盘任务（初始不显示，需 watch_start）。 */
void watch_init(void);

/** 开始显示表盘（每秒刷新一次）。 */
void watch_start(void);

/** 停止刷新（屏幕保留最后一帧）。 */
void watch_stop(void);

/** 当前是否在显示。 */
bool watch_is_running(void);

/**
 * 手动设置时间（浏览器校时用），成功返回 true。
 * year < 2000 时使用当前日期（若日期也不可信则用 2026-01-01 占位）。
 */
bool watch_set_time(int year, int month, int day, int hour, int minute, int second);

/** 读取当前本地时间，指针可为 NULL。 */
void watch_get_time(int *hour, int *minute, int *second);

/** 设置表盘底部状态行（如 MQTT 推送的服务器状态；过长会被 LVGL 截断）。 */
void watch_set_status(const char *text);
