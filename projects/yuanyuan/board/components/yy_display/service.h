#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include "esp_err.h"

enum yy_op { YY_CLEAR, YY_TEXT, YY_RECT, YY_CIRCLE, YY_BRIGHTNESS, YY_SCREEN,
    YY_SHOW_SCREEN, YY_POSITION, YY_SET_TEXT, YY_HIDE, YY_SHOW, YY_DELETE, YY_RELEASE, YY_ANIMATE_X, YY_IMAGE, YY_SIZE, YY_RADIUS, YY_COLOR, YY_OPACITY, YY_ANIMATE, YY_CANCEL };
#define YY_BATCH_MAX 16
#define YY_QUEUE_DEPTH 8
#define YY_TEXT_BYTES 96
#define YY_OBJECTS 96
typedef struct {
    int32_t op, owner, handle, parent, x, y, width, height, color, font, repeat_delay;
    char text[YY_TEXT_BYTES];
} yy_command_t;
typedef struct {
    uint32_t submitted, processed, full, errors, dma_errors;
    bool ready;
    const char *error;
} yy_stats_t;
void yy_dma_failed(const char *message);
void yy_display_start(void);
void yy_display_reset(void);
yy_stats_t yy_display_stats(void);
esp_err_t yy_submit(const void *data, size_t bytes, unsigned count);

