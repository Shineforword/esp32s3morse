/**
 * mqtt_rx.c —— 常驻 MQTT 订阅：服务器定时推送状态，表盘底部显示
 *
 * 主题：MQTT_STATUS_TOPIC（默认 esp32/status）
 * 载荷：{"text":"24.5C L0.80 M42%"}；纯文本也兼容。
 */

#include "mqtt_rx.h"

#include "sdkconfig.h"
#include "app_config.h"
#include "watch.h"
#include "wifi_softap.h"

#include "esp_log.h"
#include "mqtt_client.h"

#include <stdio.h>
#include <string.h>

static const char *TAG = "mqtt_rx";

/** 从 JSON {"text":"..."} 中取 text；不是 JSON 则原样使用。 */
static void parse_and_show(const char *data, int len)
{
    char raw[200];
    int n = len < (int)sizeof(raw) - 1 ? len : (int)sizeof(raw) - 1;
    memcpy(raw, data, (size_t)n);
    raw[n] = '\0';

    char text[200];
    text[0] = '\0';

    const char *p = strstr(raw, "\"text\"");
    if (p != NULL) {
        p = strchr(p, ':');
        if (p != NULL) {
            p++;
            while (*p == ' ' || *p == '\t') {
                p++;
            }
            size_t oi = 0;
            if (*p == '"') {
                p++;
                while (*p && *p != '"' && oi < sizeof(text) - 1) {
                    text[oi++] = *p++;
                }
            } else {
                while (*p && *p != '}' && *p != ',' && oi < sizeof(text) - 1) {
                    text[oi++] = *p++;
                }
            }
            text[oi] = '\0';
        }
    }
    if (text[0] == '\0') {
        snprintf(text, sizeof(text), "%s", raw);
    }

    if (text[0] != '\0') {
        ESP_LOGI(TAG, "status: %s", text);
        watch_set_status(text);
    }
}

static void mqtt_event_handler(void *arg, esp_event_base_t base, int32_t event_id, void *event_data)
{
    (void)arg;
    (void)base;
    esp_mqtt_event_handle_t ev = (esp_mqtt_event_handle_t)event_data;

    switch ((esp_mqtt_event_id_t)event_id) {
    case MQTT_EVENT_CONNECTED:
        esp_mqtt_client_subscribe(ev->client, MQTT_STATUS_TOPIC, 0);
        ESP_LOGI(TAG, "connected, subscribe %s", MQTT_STATUS_TOPIC);
        break;
    case MQTT_EVENT_DATA:
        parse_and_show(ev->data, ev->data_len);
        break;
    case MQTT_EVENT_DISCONNECTED:
        ESP_LOGW(TAG, "disconnected, will retry");
        break;
    default:
        break;
    }
}

void mqtt_rx_init(void)
{
    /* STA 未就绪时先连会失败并等较久才重试；这里最多等 15s 拿 IP */
    (void)wifi_sta_wait_for_ip(15000);

    esp_mqtt_client_config_t cfg = {
        .broker.address.uri = MQTT_BROKER_URI,
        .network.disable_auto_reconnect = false,
        .network.timeout_ms = 10000,
        .session.protocol_ver = MQTT_PROTOCOL_V_3_1_1,
        .session.keepalive = 30,
    };

    esp_mqtt_client_handle_t client = esp_mqtt_client_init(&cfg);
    if (client == NULL) {
        ESP_LOGE(TAG, "mqtt client init failed");
        return;
    }
    esp_mqtt_client_register_event(client, ESP_EVENT_ANY_ID, mqtt_event_handler, NULL);
    esp_err_t err = esp_mqtt_client_start(client);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "mqtt start: %s", esp_err_to_name(err));
        return;
    }
    ESP_LOGI(TAG, "subscribing %s on %s", MQTT_STATUS_TOPIC, MQTT_BROKER_URI);
}
