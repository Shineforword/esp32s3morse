# LVGL 表盘 UI：仅 DEMO_WATCH 时编译
set(srcs "")
if(CONFIG_DEMO_WATCH)
    list(APPEND srcs "ui.c" "heart_img.c")
endif()

idf_component_register(
    SRCS ${srcs}
    INCLUDE_DIRS "include"
    REQUIRES lcd lvgl__lvgl espressif__esp_lvgl_port freertos
)
