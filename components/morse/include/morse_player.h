/**
 * morse_player.h —— 摩斯「灯效播放」：队列、预览、与 WS2812 句柄绑定
 *
 * 设计要点：
 *   - 整段播放在独立 FreeRTOS 任务里执行，避免阻塞 HTTP 请求处理太久。
 *   - 预览（单点/划闪一下）与整段播放共用互斥锁，避免两路同时改灯颜色。
 */
#pragma once

#include "led_strip.h"

#include <stdbool.h>

/**
 * 初始化播放子系统：保存灯带句柄、创建互斥锁与队列、启动 morse_player 任务。
 * 应在 led_strip_new_rmt_device 成功之后调用一次。
 */
void morse_player_init(led_strip_handle_t strip);

/**
 * 预览一个符号：点红灯、划绿灯，亮对应时长后再恢复黄灯。
 * @param sym  '.' 或 '-'
 * @return     true 已执行预览；false 表示互斥锁被占用（例如正在整段播放），未闪灯
 */
bool morse_player_preview_symbol(char sym);

/**
 * 将一整条摩斯串加入播放队列（非阻塞）；实际亮灯顺序由后台任务执行。
 * @param pattern 与网页/API 相同格式的字符串
 * @return        true 入队成功；false 队列满（约 0.5 秒内未排上）
 */
bool morse_player_submit_play(const char *pattern);

/**
 * 表盘模式：显示表盘时把空闲黄灯关掉（WS2812 灭），退出表盘后恢复空闲黄灯。
 * 预览/整段播放中的红绿点划仍按原逻辑亮，播完后的空闲灯按当前模式决定。
 * @param watch_mode true=当前正在显示表盘（空闲灯灭）；false=非表盘（空闲黄灯）
 */
void morse_player_set_watch_mode(bool watch_mode);
