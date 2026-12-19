idf_component_register(SRCS "service.c" "panel.c" INCLUDE_DIRS "."
    REQUIRES esp_lcd esp_driver_spi esp_driver_ledc esp_timer)
idf_component_get_property(lvgl_target lvgl__lvgl COMPONENT_LIB)
target_compile_definitions(${lvgl_target} PUBLIC LV_CONF_PATH=${CMAKE_CURRENT_LIST_DIR}/lv_conf.h)
