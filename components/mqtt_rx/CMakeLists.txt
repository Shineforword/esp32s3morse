# 服务器状态订阅（仅 DEMO_STATUS 时编译）
set(srcs "")
if(CONFIG_DEMO_STATUS)
    list(APPEND srcs "mqtt_rx.c")
endif()

idf_component_register(
    SRCS ${srcs}
    INCLUDE_DIRS "include"
    REQUIRES watch mqtt esp_event
    PRIV_REQUIRES wifi
)
