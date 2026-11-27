# 手表/表盘组件：NTP 校时 + 每秒驱动 LCD 画表盘
set(srcs "")
if(CONFIG_DEMO_WATCH)
    list(APPEND srcs "watch.c")
endif()

idf_component_register(
    SRCS ${srcs}
    INCLUDE_DIRS "include"
    REQUIRES ui freertos lwip esp_timer
)
