#pragma once
#include "esp_err.h"
#include "lvgl.h"
#include "panel_config.h"

esp_err_t yy_panel_init(lv_display_t **display);
esp_err_t yy_backlight(unsigned percent);

