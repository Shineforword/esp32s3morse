/**
 * watch.c —— 手表/表盘：时间源（SNTP / 浏览器校时）+ 每秒刷新 ST7789 表盘
 *
 * 时间模型：直接使用系统时间（time/settimeofday）。
 *  - NTP 同步成功后自动切换到真实时间；
 *  - 未同步时可用网页把手机时间写进来；
 *  - 任务只在「秒」变化时重绘，降低 SPI 占用。
 */

#include "watch.h"

#include "sdkconfig.h"

#include "ui.h"

#include "esp_log.h"
#include "esp_sntp.h"

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>

static const char *TAG = "watch";

static volatile bool s_running;
static volatile bool s_manual_known;
static bool s_started;
static int s_last_sec = -1;

/** 状态行（MQTT 推送）：mqtt 任务写、watch 任务读，用互斥量保护 */
static char s_status[80];
static volatile int s_status_gen;
static int s_applied_gen = -1;
static SemaphoreHandle_t s_status_mx;

static void watch_task(void *arg)
{
    (void)arg;
    for (;;) {
        if (s_running) {
            time_t now = time(NULL);
            struct tm tmv;
            localtime_r(&now, &tmv);
            if (tmv.tm_sec != s_last_sec) {
                s_last_sec = tmv.tm_sec;
                bool known = (tmv.tm_year + 1900) >= 2024 || s_manual_known;
                ui_watch_update(tmv.tm_hour, tmv.tm_min, tmv.tm_sec, tmv.tm_mon + 1, tmv.tm_mday,
                                tmv.tm_wday, known);
            }
            if (s_status_mx && s_status_gen != s_applied_gen) {
                char tmp[80];
                if (xSemaphoreTake(s_status_mx, 0) == pdTRUE) {
                    memcpy(tmp, s_status, sizeof(tmp));
                    tmp[sizeof(tmp) - 1] = '\0';
                    s_applied_gen = s_status_gen;
                    xSemaphoreGive(s_status_mx);
                    ui_watch_set_status(tmp);
                }
            }
        }
        vTaskDelay(pdMS_TO_TICKS(200));
    }
}

void watch_init(void)
{
    /* 中国标准时间（UTC+8） */
    setenv("TZ", "CST-8", 1);
    tzset();

    /* SNTP：联网后自动校时（失败也不影响手动校时） */
    esp_sntp_setoperatingmode(ESP_SNTP_OPMODE_POLL);
    esp_sntp_setservername(0, "ntp.aliyun.com");
    esp_sntp_init();

    s_status_mx = xSemaphoreCreateMutex();
    if (s_status_mx == NULL) {
        ESP_LOGW(TAG, "status mutex create failed");
    }
    s_applied_gen = -1;

    BaseType_t ok = xTaskCreate(watch_task, "watch", 4096, NULL, 4, NULL);
    if (ok != pdPASS) {
        ESP_LOGE(TAG, "watch task create failed");
        return;
    }
    ESP_LOGI(TAG, "watch ready (NTP ntp.aliyun.com)");
}

void watch_start(void)
{
    if (!s_started) {
        if (ui_watch_init() != ESP_OK) {
            ESP_LOGE(TAG, "LVGL watch UI init failed");
            return;
        }
        s_started = true;
    }
    s_last_sec = -1;
    s_applied_gen = -1; /* 重新应用最近一次状态行 */
    s_running = true;
    ui_watch_redraw_all(); /* 从直绘页面切回时清除残留 */
}

void watch_stop(void)
{
    s_running = false;
}

bool watch_is_running(void)
{
    return s_running;
}

bool watch_set_time(int year, int month, int day, int hour, int minute, int second)
{
    if (hour < 0 || hour > 23 || minute < 0 || minute > 59 || second < 0 || second > 59) {
        return false;
    }

    struct tm tmv = {0};
    if (year >= 2000 && month >= 1 && month <= 12 && day >= 1 && day <= 31) {
        tmv.tm_year = year - 1900;
        tmv.tm_mon = month - 1;
        tmv.tm_mday = day;
    } else {
        time_t now = time(NULL);
        localtime_r(&now, &tmv);
        if (tmv.tm_year + 1900 < 2024) {
            tmv.tm_year = 2026 - 1900;
            tmv.tm_mon = 0;
            tmv.tm_mday = 1;
        }
    }
    tmv.tm_hour = hour;
    tmv.tm_min = minute;
    tmv.tm_sec = second;
    tmv.tm_isdst = -1;

    time_t t = mktime(&tmv);
    if (t == (time_t)-1) {
        return false;
    }
    struct timeval tv = {.tv_sec = t, .tv_usec = 0};
    if (settimeofday(&tv, NULL) != 0) {
        ESP_LOGE(TAG, "settimeofday failed");
        return false;
    }
    s_manual_known = true;
    s_last_sec = -1;
    ESP_LOGI(TAG, "time set to %04d-%02d-%02d %02d:%02d:%02d", year, month, day, hour, minute, second);
    return true;
}

void watch_get_time(int *hour, int *minute, int *second)
{
    time_t now = time(NULL);
    struct tm tmv;
    localtime_r(&now, &tmv);
    if (hour) {
        *hour = tmv.tm_hour;
    }
    if (minute) {
        *minute = tmv.tm_min;
    }
    if (second) {
        *second = tmv.tm_sec;
    }
}

void watch_set_status(const char *text)
{
    if (!text || !s_status_mx) {
        return;
    }
    if (xSemaphoreTake(s_status_mx, pdMS_TO_TICKS(50)) != pdTRUE) {
        return;
    }
    strncpy(s_status, text, sizeof(s_status) - 1);
    s_status[sizeof(s_status) - 1] = '\0';
    s_status_gen++;
    xSemaphoreGive(s_status_mx);
}
