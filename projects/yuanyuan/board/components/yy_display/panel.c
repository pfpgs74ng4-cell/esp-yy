#include "panel.h"
#include "service.h"
#include "esp_timer.h"
#include <stdlib.h>
#include "driver/ledc.h"
#include "driver/spi_master.h"
#include "esp_heap_caps.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_vendor.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

// Waveshare 1.69 inch, portrait. Change these settings together for a new panel.
enum { DIN = 11, CLK = 12, CS = 10, DC = 4, RST = 5, BL = 6,
       X_GAP = 0, Y_GAP = 20, CLOCK_HZ = 10000000, BL_ACTIVE_LOW = 0 };
#define COLOR_ORDER LCD_RGB_ELEMENT_ORDER_RGB
#define INVERT true
#define MIRROR_X false
#define MIRROR_Y false
#define SWAP_XY false
#define TRY(call) do { esp_err_t result = (call); if (result != ESP_OK) return result; } while (0)

static esp_lcd_panel_handle_t panel;
static SemaphoreHandle_t dma_done;
static esp_lcd_panel_io_handle_t io_handle;
static bool bus_owned;
static bool backlight_owned;
static bool pending, last_flush;
static int64_t flush_started;

static bool on_done(esp_lcd_panel_io_handle_t io, esp_lcd_panel_io_event_data_t *event, void *ctx) {
    BaseType_t wake = pdFALSE;
    xSemaphoreGiveFromISR(dma_done, &wake);
    return wake == pdTRUE;
}

static void flush(lv_display_t *display, const lv_area_t *area, uint8_t *pixels) {
    last_flush = lv_display_flush_is_last(display);
    flush_started = esp_timer_get_time();
    esp_err_t result = esp_lcd_panel_draw_bitmap(panel, area->x1, area->y1,
        area->x2 + 1, area->y2 + 1, pixels);
    if (result != ESP_OK) yy_dma_failed("LCD DMA submission failed");
    pending = true;
}

static void wait_flush(lv_display_t *display) {
    if (pending) {
        if (xSemaphoreTake(dma_done, pdMS_TO_TICKS(1000)) != pdTRUE)
            yy_dma_failed("LCD DMA completion timeout");
        yy_display_flush_sample(esp_timer_get_time() - flush_started, last_flush);
        pending = false;
    }
}


esp_err_t yy_backlight(unsigned percent) {
    TRY(ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_7, percent * 1023 / 100));
    return ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_7);
}

static esp_err_t init(lv_display_t **display) {
    const size_t bytes = YY_LCD_WIDTH * YY_LCD_LINES * 2;
    ledc_timer_config_t timer = {.speed_mode = LEDC_LOW_SPEED_MODE, .timer_num = LEDC_TIMER_3,
        .duty_resolution = LEDC_TIMER_10_BIT, .freq_hz = 5000, .clk_cfg = LEDC_AUTO_CLK};
    TRY(ledc_timer_config(&timer));
    ledc_channel_config_t channel = {.gpio_num = BL, .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = LEDC_CHANNEL_7, .timer_sel = LEDC_TIMER_3, .flags.output_invert = BL_ACTIVE_LOW};
    TRY(ledc_channel_config(&channel));
    backlight_owned = true;
    dma_done = xSemaphoreCreateBinary();
    if (!dma_done) return ESP_ERR_NO_MEM;
    spi_bus_config_t bus = {.mosi_io_num = DIN, .miso_io_num = -1, .sclk_io_num = CLK,
        .quadwp_io_num = -1, .quadhd_io_num = -1, .max_transfer_sz = bytes};
    TRY(spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO));
    bus_owned = true;
    esp_lcd_panel_io_spi_config_t spi = {.cs_gpio_num = CS, .dc_gpio_num = DC,
        .pclk_hz = CLOCK_HZ, .trans_queue_depth = 2, .lcd_cmd_bits = 8, .lcd_param_bits = 8,
        .on_color_trans_done = on_done};
    TRY(esp_lcd_new_panel_io_spi(SPI2_HOST, &spi, &io_handle));
    esp_lcd_panel_dev_config_t config = {.reset_gpio_num = RST, .bits_per_pixel = 16,
        .rgb_ele_order = COLOR_ORDER, .data_endian = LCD_RGB_DATA_ENDIAN_LITTLE};
    TRY(esp_lcd_new_panel_st7789(io_handle, &config, &panel));
    TRY(esp_lcd_panel_reset(panel));
    TRY(esp_lcd_panel_init(panel));
    TRY(esp_lcd_panel_set_gap(panel, X_GAP, Y_GAP));
    TRY(esp_lcd_panel_swap_xy(panel, SWAP_XY));
    TRY(esp_lcd_panel_mirror(panel, MIRROR_X, MIRROR_Y));
    TRY(esp_lcd_panel_invert_color(panel, INVERT));
    void *a = heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
    void *b = heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
    if (!a || !b) { free(a); free(b); return ESP_ERR_NO_MEM; }
    *display = lv_display_create(YY_LCD_WIDTH, YY_LCD_HEIGHT);
    if (!*display) { free(a); free(b); return ESP_ERR_NO_MEM; }
    lv_display_set_color_format(*display, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(*display, a, b, bytes, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(*display, flush);
    lv_display_set_flush_wait_cb(*display, wait_flush);
    // Paint every visible pixel while the panel and its backlight are still off.
    lv_obj_t *screen = lv_display_get_screen_active(*display);
    lv_obj_set_style_bg_color(screen, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    lv_obj_invalidate(screen);
    lv_refr_now(*display);
    wait_flush(*display);
    esp_err_t result = esp_lcd_panel_disp_on_off(panel, true);
    if (result == ESP_OK) result = yy_backlight(80);
    if (result != ESP_OK) {
        lv_display_delete(*display);
        free(a);
        free(b);
    }
    return result;
}

esp_err_t yy_panel_init(lv_display_t **display) {
    esp_err_t result = init(display);
    if (result != ESP_OK) {
        if (panel) esp_lcd_panel_del(panel);
        if (io_handle) esp_lcd_panel_io_del(io_handle);
        if (bus_owned) spi_bus_free(SPI2_HOST);
        if (dma_done) vSemaphoreDelete(dma_done);
        if (backlight_owned) ledc_stop(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_7, BL_ACTIVE_LOW);
    }
    return result;
}
