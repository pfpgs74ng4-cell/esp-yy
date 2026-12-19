#pragma once
#include "esp_err.h"
#include "lvgl.h"

#define YY_LCD_WIDTH 240
#define YY_LCD_HEIGHT 280
#define YY_LCD_LINES 12
esp_err_t yy_panel_init(lv_display_t **display);
esp_err_t yy_backlight(unsigned percent);

