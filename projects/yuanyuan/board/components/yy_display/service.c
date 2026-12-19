#include "service.h"
#include "panel.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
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
    void *resource;
    unsigned kind;
    uint32_t color;
    uint32_t paused, tracks;
} slot_t;

static slot_t slots[YY_OBJECTS];
static lv_obj_t *home;
static QueueHandle_t queue;
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static yy_stats_t stats;
static uint32_t epoch;
static bool initialized;
static struct {
    int id, owner;
    yy_object_state_t state;
} snapshots[YY_OBJECTS];
static uint32_t refreshes, fps_since;

bool yy_object_state(int owner, int id, yy_object_state_t *out) {
    bool found = false;
    portENTER_CRITICAL(&lock);
    for (unsigned i = 0; stats.ready && id > 0 && i < YY_OBJECTS; ++i) {
        if (snapshots[i].id == id && snapshots[i].owner == owner) {
            *out = snapshots[i].state;
            found = true;
            break;
        }
    }
    portEXIT_CRITICAL(&lock);
    return found;
}

void yy_display_flush_sample(uint32_t micros, bool last) {
    uint32_t now = esp_timer_get_time() / 1000;
    portENTER_CRITICAL(&lock);
    stats.flush_us = micros;
    refreshes += last;
    if (now - fps_since >= 1000) {
        stats.fps = refreshes * 1000 / (now - fps_since);
        fps_since = now;
        refreshes = 0;
    }
    portEXIT_CRITICAL(&lock);
}

static void *allocate_pixels(size_t bytes) {
    void *result = heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    return result ? result : malloc(bytes);
}


yy_stats_t yy_display_stats(void) {
    portENTER_CRITICAL(&lock);
    yy_stats_t copy = stats;
    if (stats.ready) copy.queue_used = uxQueueMessagesWaiting(queue);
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
    packet_t *p = bytes > 4096 ? allocate_pixels(sizeof(*p) + bytes) : malloc(sizeof(*p) + bytes);
    if (!p) return ESP_ERR_NO_MEM;
    memcpy(p->data, data, bytes);
    p->count = count;
    esp_err_t result = ESP_OK;
    portENTER_CRITICAL(&lock);
    p->epoch = epoch;
    p->sequence = stats.submitted + 1;
    if (!stats.ready) result = ESP_ERR_INVALID_STATE;
    else if (xQueueSend(queue, &p, 0) == pdTRUE) {
        stats.submitted++;
        unsigned used = uxQueueMessagesWaiting(queue);
        if (used > stats.queue_peak) stats.queue_peak = used;
    }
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
    free(slot->resource);
    slot->resource = NULL;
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

static void center_x(void *o, int32_t v) { lv_obj_update_layout(o); lv_obj_set_x(o, v - lv_obj_get_width(o) / 2); }
static void center_y(void *o, int32_t v) { lv_obj_update_layout(o); lv_obj_set_y(o, v - lv_obj_get_height(o) / 2); }
static void centered_width(void *o, int32_t v) {
    lv_obj_update_layout(o);
    int32_t center = lv_obj_get_x(o) + lv_obj_get_width(o) / 2;
    lv_obj_set_width(o, v);
    lv_obj_set_x(o, center - v / 2);
}

static void centered_height(void *o, int32_t v) {
    lv_obj_update_layout(o);
    int32_t center = lv_obj_get_y(o) + lv_obj_get_height(o) / 2;
    lv_obj_set_height(o, v);
    lv_obj_set_y(o, center - v / 2);
}

static void rotate(void *o, int32_t v) { lv_obj_set_style_transform_rotation(o, v, 0); }
static void scale_x(void *o, int32_t v) { lv_obj_set_style_transform_scale_x(o, v, 0); }
static void scale_y(void *o, int32_t v) { lv_obj_set_style_transform_scale_y(o, v, 0); }
static void radius(void *o, int32_t v) { lv_obj_set_style_radius(o, v, 0); }
static void shadow(void *o, int32_t v) { lv_obj_set_style_shadow_width(o, v, 0); }
static void arc_start(void *o, int32_t v) { lv_arc_set_start_angle(lv_obj_get_child(o, 0), v); }
static void arc_end(void *o, int32_t v) { lv_arc_set_end_angle(lv_obj_get_child(o, 0), v); }
static void shadow_opa(void *o, int32_t v) { lv_obj_set_style_shadow_opa(o, v, 0); }

static slot_t *slot_for(lv_obj_t *obj) {
    for (unsigned i = 0; i < YY_OBJECTS; ++i)
        if (slots[i].obj == obj) return slots + i;
    return NULL;
}

static void set_color(slot_t *s, int32_t value) {
    lv_obj_t *child = lv_obj_get_child(s->obj, 0);
    s->color = value;
    lv_color_t color = lv_color_hex(value);
    if (s->kind == YY_LINE) lv_obj_set_style_line_color(child, color, 0);
    else if (s->kind == YY_ARC) lv_obj_set_style_arc_color(child, color, LV_PART_INDICATOR);
    else if (s->kind == YY_ELLIPSE) lv_obj_set_style_bg_color(child, color, 0);
    else if (s->kind == YY_IMAGE || s->kind == YY_CANVAS) {
        lv_obj_set_style_image_recolor(child, color, 0);
        lv_obj_set_style_image_recolor_opa(child, LV_OPA_COVER, 0);
    } else if (s->label) lv_obj_set_style_text_color(s->obj, color, 0);
    else lv_obj_set_style_bg_color(s->obj, color, 0);
}

static void color_r(void *o, int32_t v);
static void color_g(void *o, int32_t v);
static void color_b(void *o, int32_t v);

static const lv_anim_exec_xcb_t setters[] = {move_x, move_y, resize_w, resize_h, set_opa,
    center_x, center_y, rotate, scale_x, scale_y, radius, shadow, arc_start, arc_end, shadow_opa, color_r, color_g, color_b, centered_width, centered_height};
static const lv_anim_path_cb_t paths[] = {lv_anim_path_linear, lv_anim_path_ease_in,
    lv_anim_path_ease_out, lv_anim_path_ease_in_out};

static void channel(void *obj, int32_t value, unsigned shift) {
    slot_t *s = slot_for(obj);
    set_color(s, (s->color & ~(255U << shift)) | ((uint32_t)value << shift));
}
static void color_r(void *o, int32_t v) { channel(o, v, 16); }
static void color_g(void *o, int32_t v) { channel(o, v, 8); }
static void color_b(void *o, int32_t v) { channel(o, v, 0); }

static int32_t property_value(lv_obj_t *obj, unsigned prop) {
    switch (prop) {
        case 0: return lv_obj_get_x(obj);
        case 1: return lv_obj_get_y(obj);
        case 2: return lv_obj_get_width(obj);
        case 3: return lv_obj_get_height(obj);
        case 4: return lv_obj_get_style_opa(obj, 0);
        case 5: return lv_obj_get_x(obj) + lv_obj_get_width(obj) / 2;
        case 6: return lv_obj_get_y(obj) + lv_obj_get_height(obj) / 2;
        case 7: return lv_obj_get_style_transform_rotation(obj, 0);
        case 8: return lv_obj_get_style_transform_scale_x(obj, 0);
        case 9: return lv_obj_get_style_transform_scale_y(obj, 0);
        case 10: return lv_obj_get_style_radius(obj, 0);
        case 11: return lv_obj_get_style_shadow_width(obj, 0);
        case 12: return lv_arc_get_angle_start(lv_obj_get_child(obj, 0));
        case 13: return lv_arc_get_angle_end(lv_obj_get_child(obj, 0));
        case 14: return lv_obj_get_style_shadow_opa(obj, 0);
        case 18: return lv_obj_get_width(obj);
        case 19: return lv_obj_get_height(obj);
        default: return (slot_for(obj)->color >> ((17 - prop) * 8)) & 255;
    }
}

static void animation_start(lv_anim_t *anim) {
    lv_obj_update_layout(anim->var);
    anim->start_value = property_value(anim->var, (uintptr_t)anim->user_data);
}

static void animate(slot_t *s, const yy_command_t *c) {
    lv_obj_t *obj = s->obj;
    unsigned prop = c->op == YY_ANIMATE_X ? 0 : c->y;
    if ((prop == 12 || prop == 13) && s->kind != YY_ARC) {
        error("angle animation requires Arc");
        return;
    }
    s->paused &= ~(1U << prop);
    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, obj);
    lv_anim_set_exec_cb(&anim, setters[prop]);
    lv_anim_set_values(&anim, 0, c->x);
    lv_anim_set_user_data(&anim, (void *)(uintptr_t)prop);
    lv_anim_set_early_apply(&anim, false);
    lv_anim_set_start_cb(&anim, animation_start);
    lv_anim_set_duration(&anim, c->width);
    if (c->op == YY_ANIMATE) {
        lv_anim_set_delay(&anim, (uint32_t)c->height + (uint32_t)(c->parent >> 1));
        lv_anim_set_path_cb(&anim, paths[c->font]);
        lv_anim_set_repeat_count(&anim, c->color < 0 ? LV_ANIM_REPEAT_INFINITE : (uint32_t)c->color + 1);
        lv_anim_set_repeat_delay(&anim, c->repeat_delay);
        if (c->parent & 1) lv_anim_set_playback_duration(&anim, c->width);
    }
    if (lv_anim_start(&anim)) s->tracks |= 1U << prop;
    else error("animation allocation failed");
}

static void style(slot_t *s, const yy_command_t *c) {
    lv_obj_t *obj = s->obj;
    switch (c->font) {
        case 0: center_x(obj, c->x); center_y(obj, c->y); break;
        case 1: rotate(obj, c->x); break;
        case 2: scale_x(obj, c->x); scale_y(obj, c->y); break;
        case 3: lv_obj_set_style_transform_pivot_x(obj, c->x, 0);
                lv_obj_set_style_transform_pivot_y(obj, c->y, 0); break;
        case 4: lv_obj_set_style_border_width(obj, c->width, 0);
                lv_obj_set_style_border_color(obj, lv_color_hex(c->color), 0);
                lv_obj_set_style_border_opa(obj, c->x, 0); break;
        case 5: shadow(obj, c->width);
                lv_obj_set_style_shadow_spread(obj, c->height, 0);
                lv_obj_set_style_shadow_color(obj, lv_color_hex(c->color), 0);
                shadow_opa(obj, c->repeat_delay);
                lv_obj_set_style_shadow_offset_x(obj, c->x, 0);
                lv_obj_set_style_shadow_offset_y(obj, c->y, 0); break;
        case 6: lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
                set_color(s, c->x);
                lv_obj_set_style_bg_grad_color(obj, lv_color_hex(c->color), 0);
                lv_obj_set_style_bg_grad_dir(obj, c->y ? LV_GRAD_DIR_VER : LV_GRAD_DIR_HOR, 0); break;
        case 7: lv_obj_move_to_index(obj, c->y); break;
        case 8: if (s->kind == YY_ARC) lv_arc_set_angles(lv_obj_get_child(obj, 0), c->x, c->y); break;
        case 9: if (s->kind == YY_CANVAS) lv_canvas_fill_bg(lv_obj_get_child(obj, 0), lv_color_hex(c->color), LV_OPA_COVER); break;
        case 11: if (s->kind == YY_CANVAS)
                    lv_canvas_set_px(lv_obj_get_child(obj, 0), c->x, c->y, lv_color_hex(c->color), LV_OPA_COVER);
                 break;
        case 10: if (s->kind == YY_ARC) lv_arc_set_rotation(lv_obj_get_child(obj, 0), c->x); break;
    }
}

static void animation_control(slot_t *s, const yy_command_t *c) {
    unsigned first = c->y < 0 ? 0 : c->y;
    unsigned end = c->y < 0 ? YY_ANIM_PROPS : first + 1;
    for (unsigned i = first; i < end; ++i) {
        uint32_t bit = 1U << i;
        if (c->op == YY_PAUSE) {
            if (lv_anim_get(s->obj, setters[i])) s->paused |= bit;
        } else {
            if (c->op == YY_CANCEL) lv_anim_delete(s->obj, setters[i]);
            else if (s->paused & bit) {
                lv_anim_t *a = lv_anim_get(s->obj, setters[i]);
                if (a) a->last_timer_run = lv_tick_get();
            }
            s->paused &= ~bit;
        }
    }
}

static bool set_points(slot_t *s, const yy_command_t *c, const uint8_t *pixels) {
    lv_point_precise_t *points = malloc(c->font * sizeof(*points));
    if (!points) { error("line allocation failed"); return false; }
    for (int n = 0; n < c->font; ++n) {
        int16_t xy[2];
        memcpy(xy, pixels + n * sizeof(xy), sizeof(xy));
        points[n] = (lv_point_precise_t){xy[0], xy[1]};
    }
    lv_line_set_points(lv_obj_get_child(s->obj, 0), points, c->font);
    free(s->resource);
    s->resource = points;
    lv_obj_set_size(s->obj, c->width, c->height);
    return true;
}

static void resize_ellipse(lv_event_t *event) {
    lv_obj_t *obj = lv_event_get_target_obj(event);
    lv_obj_t *child = lv_obj_get_child(obj, 0);
    int32_t width = lv_obj_get_width(obj);
    int32_t height = lv_obj_get_height(obj);
    int32_t size = LV_MAX(1, LV_MAX(width, height));
    lv_obj_set_size(child, size, size);
    lv_obj_set_style_transform_scale_x(child, LV_MAX(1, 256 * width / size), 0);
    lv_obj_set_style_transform_scale_y(child, LV_MAX(1, 256 * height / size), 0);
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
    if ((c->op >= YY_SHOW_SCREEN && c->op <= YY_CANCEL && c->op != YY_IMAGE) || c->op >= YY_STYLE) {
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
            case YY_COLOR: set_color(s, c->color); break;
            case YY_OPACITY: set_opa(s->obj, c->x); break;
            case YY_ANIMATE_X:
            case YY_ANIMATE: animate(s, c); break;
            case YY_STYLE: style(s, c); break;
            case YY_POINTS:
                if (s->kind == YY_LINE) set_points(s, c, pixels);
                else error("point update requires Line");
                break;
            case YY_PAUSE:
            case YY_RESUME:
            case YY_CANCEL: animation_control(s, c); break;
        }
        return;
    }
    lv_obj_t *parent = home;
    if (c->parent) {
        slot_t *screen = find(c->parent, c->owner);
        if (!screen || (!screen->screen && screen->kind != YY_CONTAINER)) { error("invalid screen"); return; }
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
        slots[i] = (slot_t){.obj = obj, .id = c->handle, .owner = c->owner, .parent = c->parent,
            .screen = c->op == YY_SCREEN, .label = c->op == YY_TEXT, .kind = c->op, .color = c->color};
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
            size_t bytes = (size_t)c->width * c->height * YY_ASSET_BYTES_PER_PIXEL;
            lv_image_dsc_t *img = allocate_pixels(sizeof(*img) + bytes);
            if (!img) { drop(slots + i); error("image allocation failed"); return; }
            memset(img, 0, sizeof(*img));
            img->header.magic = LV_IMAGE_HEADER_MAGIC;
            img->header.cf = LV_COLOR_FORMAT_RGB565;
            img->header.w = c->width;
            img->header.h = c->height;
            img->header.stride = c->width * YY_ASSET_BYTES_PER_PIXEL;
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
        } else if (c->op == YY_ARC || c->op == YY_LINE || c->op == YY_CANVAS || c->op == YY_ELLIPSE) {
            lv_obj_t *child = NULL;
            if (c->op == YY_ARC) child = lv_arc_create(obj);
            if (c->op == YY_LINE) child = lv_line_create(obj);
            if (c->op == YY_CANVAS) child = lv_canvas_create(obj);
            if (c->op == YY_ELLIPSE) child = lv_obj_create(obj);
            if (!child) { drop(slots + i); error("graphics allocation failed"); return; }
            lv_obj_remove_style_all(child);
            lv_obj_remove_flag(child, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
            lv_obj_set_size(obj, c->width, c->height);
            lv_obj_set_pos(obj, c->x, c->y);
            if (c->op == YY_ARC) {
                lv_obj_set_size(child, lv_pct(100), lv_pct(100));
                lv_obj_set_style_arc_width(child, c->font, LV_PART_INDICATOR);
                lv_obj_set_style_arc_opa(child, LV_OPA_COVER, LV_PART_INDICATOR);
                lv_obj_set_style_arc_rounded(child, true, LV_PART_INDICATOR);
                lv_arc_set_angles(child, 0, 90);
            } else if (c->op == YY_LINE) {
                if (!set_points(slots + i, c, pixels)) { drop(slots + i); return; }
                lv_obj_set_style_line_width(child, c->repeat_delay, 0);
            } else if (c->op == YY_CANVAS) {
                void *buffer = allocate_pixels(LV_CANVAS_BUF_SIZE(c->width, c->height, 16, LV_DRAW_BUF_STRIDE_ALIGN));
                if (!buffer) { drop(slots + i); error("canvas allocation failed"); return; }
                slots[i].resource = buffer;
                lv_canvas_set_buffer(child, buffer, c->width, c->height, LV_COLOR_FORMAT_RGB565);
                lv_canvas_fill_bg(child, lv_color_hex(c->color), LV_OPA_COVER);
            } else {

                lv_obj_set_style_radius(child, LV_RADIUS_CIRCLE, 0);
                lv_obj_set_style_bg_opa(child, LV_OPA_COVER, 0);
                lv_obj_set_style_transform_pivot_x(child, 0, 0);
                lv_obj_set_style_transform_pivot_y(child, 0, 0);
                lv_obj_add_event_cb(obj, resize_ellipse, LV_EVENT_SIZE_CHANGED, NULL);
                lv_obj_update_layout(obj);
            }
            if (c->op != YY_CANVAS) set_color(slots + i, c->color);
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

static void publish_objects(bool freeze_paused) {
    unsigned objects = 0, animations = 0;
    if (!freeze_paused) {
        for (unsigned i = 0; i < YY_OBJECTS; ++i)
            if (slots[i].obj && slots[i].screen) lv_obj_update_layout(slots[i].obj);
        lv_obj_update_layout(home);
    }
    for (unsigned i = 0; i < YY_OBJECTS; ++i) {
        slot_t *s = slots + i;
        uint32_t running = 0;
        if (s->obj) {
            objects++;
            for (unsigned prop = 0; prop < YY_ANIM_PROPS; ++prop) {
                if (!((freeze_paused ? s->paused : s->tracks) & (1U << prop))) continue;
                lv_anim_t *a = lv_anim_get(s->obj, setters[prop]);
                if (!a) continue;
                if (freeze_paused) a->last_timer_run = lv_tick_get();
                running |= 1U << prop;
                animations++;
            }
        }
        if (freeze_paused) continue;
        s->tracks = running;
        s->paused &= running;
        yy_object_state_t state = {0};
        if (s->obj) state = (yy_object_state_t){lv_obj_get_x(s->obj), lv_obj_get_y(s->obj),
            lv_obj_get_width(s->obj), lv_obj_get_height(s->obj), running, s->paused & running};
        portENTER_CRITICAL(&lock);
        snapshots[i].id = s->obj ? s->id : 0;
        snapshots[i].owner = s->owner;
        snapshots[i].state = state;
        portEXIT_CRITICAL(&lock);
    }
    if (!freeze_paused) {
        portENTER_CRITICAL(&lock);
        stats.objects = objects;
        stats.animations = animations;
        portEXIT_CRITICAL(&lock);
    }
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
            publish_objects(false);
            portENTER_CRITICAL(&lock);
            stats.ready = epoch == active_epoch;
            portEXIT_CRITICAL(&lock);
        }
        publish_objects(true);
        uint32_t wait = lv_timer_handler();
        publish_objects(false);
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
                if (cmd.op == YY_IMAGE) cursor += (size_t)cmd.width * cmd.height * YY_ASSET_BYTES_PER_PIXEL;
                if (cmd.op == YY_LINE || cmd.op == YY_POINTS) cursor += cmd.font * 4;
            }
        }
        publish_objects(false);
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
