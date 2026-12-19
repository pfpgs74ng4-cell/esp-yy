#include "components/yy_display/service.h"
#include "py/runtime.h"
#include "py/mperrno.h"
#include <string.h>
#include "esp_heap_caps.h"

// Python packs eleven little-endian int32 fields followed by a NUL-terminated UTF-8 field.
_Static_assert(sizeof(yy_command_t) == 140, "display wire format");
static mp_obj_t submit(mp_obj_t data) {
    mp_buffer_info_t buf;
    mp_get_buffer_raise(data, &buf, MP_BUFFER_READ);
    size_t offset = 0;
    unsigned n = 0;
    size_t payload = 0;
    if (!buf.len || buf.len > YY_BATCH_MAX * sizeof(yy_command_t) + YY_PAYLOAD_MAX)
        mp_raise_ValueError(MP_ERROR_TEXT("invalid display batch size"));
    while (offset < buf.len) {
        yy_command_t c;
        if (++n > YY_BATCH_MAX || buf.len - offset < sizeof(c))
            mp_raise_ValueError(MP_ERROR_TEXT("invalid display batch"));
        memcpy(&c, (char *)buf.buf + offset, sizeof(c));
        offset += sizeof(c);
        if (c.op < YY_CLEAR || c.op > YY_POINTS || c.text[YY_TEXT_BYTES - 1] ||
            (c.op != YY_ANIMATE && c.op != YY_STYLE && (c.x < -32768 || c.x > 32767)) || c.width < 0 || c.width > 32767 ||
            c.y < -32768 || c.y > 32767 || c.height < 0 || c.height > 32767 ||
            (c.op == YY_BRIGHTNESS && c.width > 100) ||
            (c.op == YY_OPACITY && c.x != (uint8_t)c.x) ||
            ((c.op == YY_CANCEL || c.op == YY_PAUSE || c.op == YY_RESUME) && (c.y < -1 || c.y >= YY_ANIM_PROPS)) ||
            (c.op == YY_ANIMATE && (c.y < 0 || c.y >= YY_ANIM_PROPS || c.font < 0 || c.font > 3 ||
             c.color < -1 || c.color > 65535 || !c.width || c.repeat_delay < 0 ||
             ((c.y == 2 || c.y == 3 || c.y >= 18) && (c.x < 0 || c.x > 32767)) || ((c.y == 4 || (c.y >= 14 && c.y <= 17)) && (c.x < 0 || c.x > 255)))))
            mp_raise_ValueError(MP_ERROR_TEXT("invalid display command"));
        if ((c.op == YY_ELLIPSE && (!c.width || !c.height)) ||
            (c.op == YY_ARC && (!c.width || c.font < 1 || c.font > 64)) ||
            (c.op == YY_STYLE && (c.font < 0 || c.font > 11)))
            mp_raise_ValueError(MP_ERROR_TEXT("invalid graphics parameter"));
        size_t bytes = 0;
        if (c.op == YY_IMAGE || c.op == YY_CANVAS) {
            if (!c.width || !c.height || c.width > YY_LCD_WIDTH || c.height > YY_LCD_HEIGHT)
                mp_raise_ValueError(MP_ERROR_TEXT("invalid RGB565 dimensions"));
            if (c.op == YY_IMAGE) bytes = (size_t)c.width * c.height * YY_ASSET_BYTES_PER_PIXEL;
        } else if (c.op == YY_LINE || c.op == YY_POINTS) {
            if (c.font < 2 || c.font > YY_POINTS_MAX)
                mp_raise_ValueError(MP_ERROR_TEXT("invalid point count"));
            bytes = c.font * 4;
        }
        if (bytes > buf.len - offset)
            mp_raise_ValueError(MP_ERROR_TEXT("truncated display payload"));
        payload += bytes;
        if (payload > YY_PAYLOAD_MAX)
            mp_raise_msg(&mp_type_OverflowError, MP_ERROR_TEXT("display payload exceeds capacity"));
        offset += bytes;
    }
    esp_err_t result = yy_submit(buf.buf, buf.len, n);
    if (result == ESP_ERR_NO_MEM) mp_raise_OSError(MP_ENOMEM);
    if (result == ESP_ERR_TIMEOUT) mp_raise_OSError(MP_EAGAIN);
    if (result != ESP_OK) mp_raise_OSError(MP_ENODEV);
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_1(submit_obj, submit);

static mp_obj_t state(void) {
    yy_stats_t s = yy_display_stats();
    mp_obj_t values[] = {mp_obj_new_bool(s.ready), mp_obj_new_int_from_uint(s.submitted),
        mp_obj_new_int_from_uint(s.processed), mp_obj_new_int_from_uint(s.full),
        mp_obj_new_int_from_uint(s.errors), mp_obj_new_int_from_uint(s.dma_errors),
        s.error ? mp_obj_new_str(s.error, strlen(s.error)) : mp_const_none,
        mp_obj_new_int_from_uint(s.objects), mp_obj_new_int_from_uint(s.animations),
        mp_obj_new_int_from_uint(s.queue_used), mp_obj_new_int_from_uint(s.queue_peak),
        mp_obj_new_int_from_uint(s.fps), mp_obj_new_int_from_uint(s.flush_us)};
    return mp_obj_new_tuple(MP_ARRAY_SIZE(values), values);
}
static MP_DEFINE_CONST_FUN_OBJ_0(state_obj, state);
static mp_obj_t object_state(mp_obj_t owner, mp_obj_t handle) {
    yy_object_state_t object;
    if (!yy_object_state(mp_obj_get_int(owner), mp_obj_get_int(handle), &object))
        mp_raise_ValueError(MP_ERROR_TEXT("invalid or unpublished display handle"));
    mp_obj_t values[] = { mp_obj_new_int(object.x), mp_obj_new_int(object.y),
        mp_obj_new_int(object.width), mp_obj_new_int(object.height),
        mp_obj_new_int_from_uint(object.running), mp_obj_new_int_from_uint(object.paused) };
    return mp_obj_new_tuple(MP_ARRAY_SIZE(values), values);
}
static MP_DEFINE_CONST_FUN_OBJ_2(object_state_obj, object_state);

static mp_obj_t memory(void) {
    mp_obj_t values[] = {
        mp_obj_new_int_from_uint(heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)),
        mp_obj_new_int_from_uint(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)),
        mp_obj_new_int_from_uint(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA)),
    };
    return mp_obj_new_tuple(MP_ARRAY_SIZE(values), values);
}
static MP_DEFINE_CONST_FUN_OBJ_0(memory_obj, memory);

static mp_obj_t capabilities(void) {
    const char format[] = "RGB565";
    mp_obj_t values[] = {
        MP_OBJ_NEW_SMALL_INT(YY_LCD_WIDTH), MP_OBJ_NEW_SMALL_INT(YY_LCD_HEIGHT),
        mp_obj_new_str(format, sizeof(format) - 1),
        MP_OBJ_NEW_SMALL_INT(YY_ASSET_BYTES_PER_PIXEL),
        MP_OBJ_NEW_SMALL_INT(YY_BATCH_MAX), mp_obj_new_int_from_uint(YY_PAYLOAD_MAX),
        MP_OBJ_NEW_SMALL_INT(YY_QUEUE_DEPTH), MP_OBJ_NEW_SMALL_INT(YY_OBJECTS),
        MP_OBJ_NEW_SMALL_INT(YY_POINTS_MAX),
        mp_obj_new_int_from_uint(YY_LCD_DMA_BUFFER_BYTES * YY_LCD_DMA_BUFFER_COUNT),
    };
    return mp_obj_new_tuple(MP_ARRAY_SIZE(values), values);
}
static MP_DEFINE_CONST_FUN_OBJ_0(capabilities_obj, capabilities);

static const mp_rom_map_elem_t globals_table[] = {
    { MP_ROM_QSTR(MP_QSTR___name__), MP_ROM_QSTR(MP_QSTR__display) },
    { MP_ROM_QSTR(MP_QSTR_submit), MP_ROM_PTR(&submit_obj) },
    { MP_ROM_QSTR(MP_QSTR_object_state), MP_ROM_PTR(&object_state_obj) },
    { MP_ROM_QSTR(MP_QSTR_memory), MP_ROM_PTR(&memory_obj) },
    { MP_ROM_QSTR(MP_QSTR_capabilities), MP_ROM_PTR(&capabilities_obj) },
    { MP_ROM_QSTR(MP_QSTR_state), MP_ROM_PTR(&state_obj) },
};
static MP_DEFINE_CONST_DICT(globals_dict, globals_table);
const mp_obj_module_t yy_display_module = {
    .base = { &mp_type_module }, .globals = (mp_obj_dict_t *)&globals_dict,
};
MP_REGISTER_MODULE(MP_QSTR__display, yy_display_module);

