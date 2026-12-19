#include "service.h"
#include "panel.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include <stdlib.h>
#include <string.h>

typedef struct {
    uint32_t epoch, sequence;
    unsigned count;
    uint8_t data[];
} packet_t;

typedef struct {
    lv_obj_t *obj;
    int id, owner, parent;
    bool screen, label;
    lv_image_dsc_t *image;
} slot_t;

static slot_t slots[YY_OBJECTS];
static lv_obj_t *home;
static QueueHandle_t queue;
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static yy_stats_t stats;
static uint32_t epoch;
static bool initialized;

yy_stats_t yy_display_stats(void) {
    portENTER_CRITICAL(&lock);
    yy_stats_t copy = stats;
    portEXIT_CRITICAL(&lock);
    return copy;
}

static void error(const char *message) {
    portENTER_CRITICAL(&lock);
    stats.errors++;
    stats.error = message;
    portEXIT_CRITICAL(&lock);
}

// A driver timeout may leave DMA reading a buffer. Quarantine the worker
// and keep that memory valid; other tasks continue and can inspect the error.
static void stop_worker(const char *message, bool dma) {
    error(message);
    portENTER_CRITICAL(&lock);
    stats.ready = false;
    if (dma) stats.dma_errors++;
    portEXIT_CRITICAL(&lock);
    packet_t *p;
    while (xQueueReceive(queue, &p, 0) == pdTRUE) free(p);
    vTaskSuspend(NULL);
}

void yy_lv_assert_failed(void) { stop_worker("LVGL assertion or allocation failure", false); }
void yy_dma_failed(const char *message) { stop_worker(message, true); }

esp_err_t yy_submit(const void *data, size_t bytes, unsigned count) {
    if (!count || count > YY_BATCH_MAX) return ESP_ERR_INVALID_ARG;
    packet_t *p = malloc(sizeof(*p) + bytes);
    if (!p) return ESP_ERR_NO_MEM;
    memcpy(p->data, data, bytes);
    p->count = count;
    esp_err_t result = ESP_OK;
    portENTER_CRITICAL(&lock);
    p->epoch = epoch;
    p->sequence = stats.submitted + 1;
    if (!stats.ready) result = ESP_ERR_INVALID_STATE;
    else if (xQueueSend(queue, &p, 0) == pdTRUE) stats.submitted++;
    else { stats.full++; result = ESP_ERR_TIMEOUT; }
    portEXIT_CRITICAL(&lock);
    if (result != ESP_OK) free(p);
    return result;
}

static slot_t *find(int id, int owner) {
    for (unsigned i = 0; i < YY_OBJECTS; ++i)
        if (slots[i].obj && slots[i].id == id && slots[i].owner == owner) return &slots[i];
    return NULL;
}

static void forget(lv_event_t *event) {
    slot_t *slot = lv_event_get_user_data(event);
    if (slot->image) {
        lv_image_cache_drop(slot->image);
        free(slot->image);
        slot->image = NULL;
    }
    slot->obj = NULL;
}

static void drop(slot_t *slot) {
    if (slot->obj == lv_screen_active()) lv_screen_load(home);
    lv_obj_delete(slot->obj);
}

static void move_x(void *obj, int32_t x) {
    lv_obj_set_x(obj, x);
}

static void move_y(void *o, int32_t v) { lv_obj_set_y(o, v); }
static void resize_w(void *o, int32_t v) { lv_obj_set_width(o, v); }
static void resize_h(void *o, int32_t v) { lv_obj_set_height(o, v); }
static void set_opa(void *o, int32_t v) { lv_obj_set_style_opa(o, v, 0); }

static const lv_anim_exec_xcb_t setters[] = {move_x, move_y, resize_w, resize_h, set_opa};
static const lv_anim_path_cb_t paths[] = {lv_anim_path_linear, lv_anim_path_ease_in,
    lv_anim_path_ease_out, lv_anim_path_ease_in_out};

static void animate(lv_obj_t *obj, const yy_command_t *c) {
    int prop = c->op == YY_ANIMATE_X ? 0 : c->y;
    lv_obj_update_layout(obj);
    int32_t start;
    switch (prop) {
        case 0: start = lv_obj_get_x(obj); break;
        case 1: start = lv_obj_get_y(obj); break;
        case 2: start = lv_obj_get_width(obj); break;
        case 3: start = lv_obj_get_height(obj); break;
        default: start = lv_obj_get_style_opa(obj, 0); break;
    }
    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, obj);
    lv_anim_set_exec_cb(&anim, setters[prop]);
    lv_anim_set_values(&anim, start, c->x);
    lv_anim_set_duration(&anim, c->width);
    if (c->op == YY_ANIMATE) {
        lv_anim_set_delay(&anim, c->height);
        lv_anim_set_path_cb(&anim, paths[c->font]);
        lv_anim_set_repeat_count(&anim, c->color < 0 ? LV_ANIM_REPEAT_INFINITE : (uint32_t)c->color + 1);
        lv_anim_set_repeat_delay(&anim, c->repeat_delay);
        if (c->parent) lv_anim_set_playback_duration(&anim, c->width);
    }
    if (!lv_anim_start(&anim)) error("animation allocation failed");
}

static void apply(const yy_command_t *c, const uint8_t *pixels) {
    slot_t *s = find(c->handle, c->owner);
    if (c->op == YY_RELEASE) {
        for (unsigned i = 0; i < YY_OBJECTS; ++i)
            if (slots[i].obj && slots[i].owner == c->owner) drop(slots + i);
        return;
    }
    if (c->op == YY_BRIGHTNESS) {
        if (yy_backlight(c->width) != ESP_OK) error("backlight update failed");
        return;
    }
    if (c->op >= YY_SHOW_SCREEN && c->op != YY_IMAGE) {
        if (!s) { error("invalid display handle"); return; }
        switch (c->op) {
            case YY_SHOW_SCREEN: if (s->screen) lv_screen_load(s->obj); break;
            case YY_POSITION: lv_obj_set_pos(s->obj, c->x, c->y); break;
            case YY_SET_TEXT:
                if (s->label) lv_label_set_text(lv_obj_get_child(s->obj, 0), c->text);
                break;
            case YY_HIDE: lv_obj_add_flag(s->obj, LV_OBJ_FLAG_HIDDEN); break;
            case YY_SHOW: lv_obj_remove_flag(s->obj, LV_OBJ_FLAG_HIDDEN); break;
            case YY_DELETE: drop(s); break;
            case YY_SIZE:
                lv_obj_set_size(s->obj, c->width, c->height);
                if (s->label) lv_obj_set_width(lv_obj_get_child(s->obj, 0), lv_pct(100));
                break;
            case YY_RADIUS:
                lv_obj_set_style_radius(s->obj, c->width, 0);
                lv_obj_set_style_clip_corner(s->obj, true, 0);
                break;
            case YY_COLOR:
                if (s->image) {
                    lv_obj_t *image = lv_obj_get_child(s->obj, 0);
                    lv_obj_set_style_image_recolor(image, lv_color_hex(c->color), 0);
                    lv_obj_set_style_image_recolor_opa(image, LV_OPA_COVER, 0);
                } else if (s->label) lv_obj_set_style_text_color(s->obj, lv_color_hex(c->color), 0);
                else lv_obj_set_style_bg_color(s->obj, lv_color_hex(c->color), 0);
                break;
            case YY_OPACITY: set_opa(s->obj, c->x); break;
            case YY_ANIMATE_X:
            case YY_ANIMATE: animate(s->obj, c); break;
            case YY_CANCEL: lv_anim_delete(s->obj, c->y < 0 ? NULL : setters[c->y]); break;
        }
        return;
    }
    lv_obj_t *parent = home;
    if (c->parent) {
        slot_t *screen = find(c->parent, c->owner);
        if (!screen || !screen->screen) { error("invalid screen"); return; }
        parent = screen->obj;
    }
    if (c->op == YY_CLEAR) {
        lv_obj_clean(parent);
        lv_obj_set_style_bg_color(parent, lv_color_hex(c->color), 0);
        lv_obj_set_style_bg_opa(parent, LV_OPA_COVER, 0);
        return;
    }
    for (unsigned i = 0; i < YY_OBJECTS; ++i) {
        if (slots[i].obj) continue;
        lv_obj_t *obj = lv_obj_create(c->op == YY_SCREEN ? NULL : parent);
        if (!obj) { error("LVGL allocation failed"); return; }
        slots[i] = (slot_t){obj, c->handle, c->owner, c->parent, c->op == YY_SCREEN, c->op == YY_TEXT};
        if (!lv_obj_add_event_cb(obj, forget, LV_EVENT_DELETE, &slots[i])) {
            slots[i].obj = NULL;
            lv_obj_delete(obj);
            error("LVGL event allocation failed");
            return;
        }
        lv_obj_remove_style_all(obj);
        lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
        if (c->op == YY_SCREEN) {
            lv_obj_set_size(obj, YY_LCD_WIDTH, YY_LCD_HEIGHT);
            lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
            lv_obj_set_style_bg_color(obj, lv_color_black(), 0);
        } else if (c->op == YY_TEXT) {
            // Rounded clipping applies to children, including the label glyphs.
            lv_obj_t *label = lv_label_create(obj);
            if (!label) { drop(slots + i); error("label allocation failed"); return; }
            lv_obj_remove_style_all(label);
            lv_obj_set_style_text_color(obj, lv_color_hex(c->color), 0);
            lv_obj_set_style_text_font(obj, c->font == 24 ? &lv_font_montserrat_24 : &lv_font_montserrat_14, 0);
            lv_label_set_text(label, c->text);
            lv_obj_set_size(label, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
            lv_obj_set_size(obj, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
            lv_obj_set_pos(obj, c->x, c->y);
        } else if (c->op == YY_IMAGE) {
            size_t bytes = c->width * c->height * 2;
            lv_image_dsc_t *img = calloc(1, sizeof(*img) + bytes);
            if (!img) { drop(slots + i); error("image allocation failed"); return; }
            img->header.magic = LV_IMAGE_HEADER_MAGIC;
            img->header.cf = LV_COLOR_FORMAT_RGB565;
            img->header.w = c->width;
            img->header.h = c->height;
            img->header.stride = 2 * c->width;
            img->data_size = bytes;
            img->data = (uint8_t *)(img + 1);
            memcpy(img + 1, pixels, bytes);
            slots[i].image = img;
            lv_obj_t *child = lv_image_create(obj);
            if (!child) { drop(slots + i); error("image widget allocation failed"); return; }
            lv_image_set_src(child, img);
            lv_obj_set_size(child, lv_pct(100), lv_pct(100));
            lv_image_set_inner_align(child, LV_IMAGE_ALIGN_STRETCH);
            lv_obj_set_size(obj, c->width, c->height);
            lv_obj_set_pos(obj, c->x, c->y);
        } else {
            lv_obj_set_size(obj, c->width, c->height);
            lv_obj_set_pos(obj, c->x, c->y);
            lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
            lv_obj_set_style_bg_color(obj, lv_color_hex(c->color), 0);
            if (c->op == YY_CIRCLE) lv_obj_set_style_radius(obj, LV_RADIUS_CIRCLE, 0);
        }
        return;
    }
    error("display object limit reached");
}

static uint32_t millis(void) { return esp_timer_get_time() / 1000; }

static void worker(void *unused) {
    lv_init();
    lv_tick_set_cb(millis);
    lv_display_t *display;
    esp_err_t result = yy_panel_init(&display);
    if (result != ESP_OK) {
        error(esp_err_to_name(result));
        vTaskDelete(NULL);
        return;
    }
    home = lv_screen_active();
    uint32_t active_epoch = 0;
    portENTER_CRITICAL(&lock);
    initialized = true;
    stats.ready = true;
    portEXIT_CRITICAL(&lock);
    for (;;) {
        portENTER_CRITICAL(&lock);
        uint32_t wanted = epoch;
        portEXIT_CRITICAL(&lock);
        if (wanted != active_epoch) {
            for (unsigned i = 0; i < YY_OBJECTS; ++i)
                if (slots[i].obj) drop(slots + i);
            active_epoch = wanted;
            portENTER_CRITICAL(&lock);
            stats.ready = epoch == active_epoch;
            portEXIT_CRITICAL(&lock);
        }
        uint32_t wait = lv_timer_handler();
        packet_t *p;
        if (wait > 20) wait = 20;
        if (xQueueReceive(queue, &p, pdMS_TO_TICKS(wait) + 1) != pdTRUE) continue;
        portENTER_CRITICAL(&lock);
        bool current = p->epoch == epoch && epoch == active_epoch;
        portEXIT_CRITICAL(&lock);
        if (current) {
            const uint8_t *cursor = p->data;
            for (unsigned i = 0; i < p->count; ++i) {
                yy_command_t cmd;
                memcpy(&cmd, cursor, sizeof(cmd));
                cursor += sizeof(cmd);
                apply(&cmd, cursor);
                if (cmd.op == YY_IMAGE) cursor += cmd.width * cmd.height * 2;
            }
        }
        portENTER_CRITICAL(&lock);
        stats.processed = p->sequence;
        portEXIT_CRITICAL(&lock);
        free(p);
    }
}

void yy_display_start(void) {
    queue = xQueueCreate(YY_QUEUE_DEPTH, sizeof(packet_t *));
    if (!queue || xTaskCreate(worker, "yy_display", 8192, NULL, 3, NULL) != pdPASS) {
        if (queue) vQueueDelete(queue);
        error("could not start display task");
    }
}

void yy_display_reset(void) {
    portENTER_CRITICAL(&lock);
    epoch++;
    if (initialized) stats.ready = false;
    portEXIT_CRITICAL(&lock);
}
