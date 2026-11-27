/**
 * mqtt_rx.h —— 常驻订阅服务器状态（esp32/status），交给表盘显示
 */
#pragma once

/** 连接 broker 并订阅状态主题（断线自动重连）。 */
void mqtt_rx_init(void);
