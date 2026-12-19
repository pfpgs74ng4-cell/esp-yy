#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include "esp_err.h"
#include "panel_config.h"

enum yy_op { YY_CLEAR, YY_TEXT, YY_RECT, YY_CIRCLE, YY_BRIGHTNESS, YY_SCREEN,
    YY_SHOW_SCREEN, YY_POSITION, YY_SET_TEXT, YY_HIDE, YY_SHOW, YY_DELETE, YY_RELEASE, YY_ANIMATE_X, YY_IMAGE, YY_SIZE, YY_RADIUS, YY_COLOR, YY_OPACITY, YY_ANIMATE, YY_CANCEL, YY_ARC, YY_LINE, YY_CANVAS, YY_CONTAINER, YY_ELLIPSE, YY_STYLE, YY_PAUSE, YY_RESUME, YY_POINTS };
#define YY_BATCH_MAX 128
// Python image and canvas assets use RGB565 independently of the panel driver.
#define YY_ASSET_BYTES_PER_PIXEL 2
#define YY_PAYLOAD_MAX (YY_LCD_WIDTH * YY_LCD_HEIGHT * YY_ASSET_BYTES_PER_PIXEL)
#define YY_POINTS_MAX 128
#define YY_ANIM_PROPS 20
#define YY_QUEUE_DEPTH 8
#define YY_TEXT_BYTES 96
#define YY_OBJECTS 96
typedef struct {
    int32_t op, owner, handle, parent, x, y, width, height, color, font, repeat_delay;
    char text[YY_TEXT_BYTES];
} yy_command_t;
typedef struct {
    uint32_t submitted, processed, full, errors, dma_errors;
    uint32_t objects, animations, queue_used, queue_peak, fps, flush_us;
    bool ready;
    const char *error;
} yy_stats_t;
typedef struct {
    int32_t x, y, width, height;
    uint32_t running, paused;
} yy_object_state_t;
bool yy_object_state(int owner, int id, yy_object_state_t *out);
void yy_display_flush_sample(uint32_t micros, bool last);
void yy_dma_failed(const char *message);
void yy_display_start(void);
void yy_display_reset(void);
yy_stats_t yy_display_stats(void);
esp_err_t yy_submit(const void *data, size_t bytes, unsigned count);

