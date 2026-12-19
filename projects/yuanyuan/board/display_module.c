#include "components/yy_display/service.h"
#include "py/runtime.h"
#include "py/mperrno.h"
#include <string.h>

// Python packs eleven little-endian int32 fields followed by a NUL-terminated UTF-8 field.
_Static_assert(sizeof(yy_command_t) == 140, "display wire format");
static mp_obj_t submit(mp_obj_t data) {
    mp_buffer_info_t buf;
    mp_get_buffer_raise(data, &buf, MP_BUFFER_READ);
    size_t offset = 0;
    unsigned n = 0;
    if (!buf.len || buf.len > YY_BATCH_MAX * sizeof(yy_command_t) + 240 * 280 * 2)
        mp_raise_ValueError(MP_ERROR_TEXT("invalid display batch size"));
    while (offset < buf.len) {
        yy_command_t c;
        if (++n > YY_BATCH_MAX || buf.len - offset < sizeof(c))
            mp_raise_ValueError(MP_ERROR_TEXT("invalid display batch"));
        memcpy(&c, (char *)buf.buf + offset, sizeof(c));
        offset += sizeof(c);
        if (c.op < YY_CLEAR || c.op > YY_CANCEL || c.text[YY_TEXT_BYTES - 1] ||
            c.x < -32768 || c.x > 32767 || c.width < 0 || c.width > 32767 ||
            c.y < -32768 || c.y > 32767 || c.height < 0 || c.height > 32767 ||
            (c.op == YY_BRIGHTNESS && c.width > 100) ||
            (c.op == YY_OPACITY && c.x != (uint8_t)c.x) ||
            (c.op == YY_CANCEL && (c.y < -1 || c.y > 4)) ||
            (c.op == YY_ANIMATE && (c.y < 0 || c.y > 4 || c.font < 0 || c.font > 3 ||
             c.color < -1 || c.color > 65535 || !c.width || c.repeat_delay < 0 ||
             (c.y >= 2 && c.x < 0) || (c.y == 4 && c.x > 255))))
            mp_raise_ValueError(MP_ERROR_TEXT("invalid display command"));
        if (c.op == YY_IMAGE) {
            size_t bytes = (size_t)c.width * c.height * 2;
            if (!bytes || bytes > buf.len - offset || c.width > 240 || c.height > 280)
                mp_raise_ValueError(MP_ERROR_TEXT("invalid RGB565 image"));
            offset += bytes;
        }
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
        s.error ? mp_obj_new_str(s.error, strlen(s.error)) : mp_const_none};
    return mp_obj_new_tuple(MP_ARRAY_SIZE(values), values);
}
static MP_DEFINE_CONST_FUN_OBJ_0(state_obj, state);
static const mp_rom_map_elem_t globals_table[] = {
    { MP_ROM_QSTR(MP_QSTR___name__), MP_ROM_QSTR(MP_QSTR__display) },
    { MP_ROM_QSTR(MP_QSTR_submit), MP_ROM_PTR(&submit_obj) },
    { MP_ROM_QSTR(MP_QSTR_state), MP_ROM_PTR(&state_obj) },
};
static MP_DEFINE_CONST_DICT(globals_dict, globals_table);
const mp_obj_module_t yy_display_module = {
    .base = { &mp_type_module }, .globals = (mp_obj_dict_t *)&globals_dict,
};
MP_REGISTER_MODULE(MP_QSTR__display, yy_display_module);

