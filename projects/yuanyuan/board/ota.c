#include <ctype.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "esp_err.h"
#include "esp_netif_sntp.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "mbedtls/sha256.h"
#include "py/mperrno.h"
#include "py/runtime.h"

#define OTA_HASH_SIZE 32
#define OTA_HEALTH_TIMEOUT_MS 90000

static SemaphoreHandle_t ota_mutex;
static SemaphoreHandle_t ota_time_mutex;
static const char *ota_state = "idle";
static char ota_error[128];
static unsigned long ota_bytes;
static unsigned long ota_total;
static esp_ota_handle_t ota_handle;
static const esp_partition_t *ota_partition;
static bool ota_open;
static bool ota_sha_initialized;
static bool ota_has_hash;
static unsigned char ota_expected_hash[OTA_HASH_SIZE];
static mbedtls_sha256_context ota_sha;

static void ota_set_state(const char *state, const char *error) {
    xSemaphoreTake(ota_mutex, portMAX_DELAY);
    ota_state = state;
    snprintf(ota_error, sizeof(ota_error), "%s", error ? error : "");
    xSemaphoreGive(ota_mutex);
}

static void ota_health_watchdog(void *arg) {
    (void)arg;
    vTaskDelay(pdMS_TO_TICKS(OTA_HEALTH_TIMEOUT_MS));
    const esp_partition_t *running = esp_ota_get_running_partition();
    esp_ota_img_states_t state;
    esp_err_t err = esp_ota_get_state_partition(running, &state);
    if (err != ESP_OK || state == ESP_OTA_IMG_PENDING_VERIFY) {
        printf("OTA: startup confirmation timed out; restarting for rollback\n");
        esp_restart();
    }
    vTaskDelete(NULL);
}

void yuanyuan_ota_init(void) {
    ota_mutex = xSemaphoreCreateMutex();
    ota_time_mutex = xSemaphoreCreateMutex();
    ESP_ERROR_CHECK(ota_mutex && ota_time_mutex ? ESP_OK : ESP_ERR_NO_MEM);
    const esp_partition_t *running = esp_ota_get_running_partition();
    esp_ota_img_states_t state;
    esp_err_t err = esp_ota_get_state_partition(running, &state);
    if (err == ESP_OK && state == ESP_OTA_IMG_PENDING_VERIFY) {
        if (xTaskCreate(ota_health_watchdog, "ota_health", 3072, NULL, 5, NULL) != pdPASS) {
            printf("OTA: cannot start rollback watchdog; restarting\n");
            esp_restart();
        }
    } else if (err != ESP_OK && err != ESP_ERR_NOT_FOUND) {
        printf("OTA: cannot inspect running partition: %s\n", esp_err_to_name(err));
        esp_restart();
    }
}

static esp_err_t ota_sync_time(void) {
    if (xSemaphoreTake(ota_time_mutex, pdMS_TO_TICKS(25000)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }
    time_t now;
    time(&now);
    if (now >= 1704067200) {
        xSemaphoreGive(ota_time_mutex);
        return ESP_OK;
    }
    esp_sntp_config_t config = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
    esp_err_t err = esp_netif_sntp_init(&config);
    if (err != ESP_OK) {
        xSemaphoreGive(ota_time_mutex);
        return err;
    }
    err = esp_netif_sntp_sync_wait(pdMS_TO_TICKS(20000));
    esp_netif_sntp_deinit();
    xSemaphoreGive(ota_time_mutex);
    return err;
}

static void ota_sync_time_task(void *arg) {
    (void)arg;
    esp_err_t err = ota_sync_time();
    if (err != ESP_OK) {
        printf("OTA: NTP synchronization failed: %s\n", esp_err_to_name(err));
    }
    vTaskDelete(NULL);
}

static mp_obj_t ota_start_time_sync(void) {
    if (xTaskCreate(ota_sync_time_task, "ota_time", 4096, NULL, 5, NULL) != pdPASS) {
        mp_raise_OSError(MP_ENOMEM);
    }
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_0(ota_start_time_sync_obj, ota_start_time_sync);

static void ota_release(void) {
    if (ota_open) {
        esp_err_t err = esp_ota_abort(ota_handle);
        if (err != ESP_OK) {
            printf("OTA: abort failed: %s\n", esp_err_to_name(err));
        }
        ota_open = false;
    }
    if (ota_sha_initialized) {
        mbedtls_sha256_free(&ota_sha);
        ota_sha_initialized = false;
    }
}

static void ota_fail(const char *message, esp_err_t err) {
    ota_release();
    char detail[sizeof(ota_error)];
    snprintf(detail, sizeof(detail), "%s (%s)", message, esp_err_to_name(err));
    printf("OTA: %s\n", detail);
    ota_set_state("failed", detail);
}

static mp_obj_t ota_begin(mp_obj_t length_in, mp_obj_t hash_in) {
    mp_int_t length = mp_obj_get_int(length_in);
    size_t hash_len;
    const char *hash = mp_obj_str_get_data(hash_in, &hash_len);
    if (length <= 0) {
        mp_raise_ValueError(MP_ERROR_TEXT("invalid firmware size"));
    }
    if (hash_len != 0 && hash_len != OTA_HASH_SIZE * 2) {
        mp_raise_ValueError(MP_ERROR_TEXT("SHA-256 must contain 64 hexadecimal characters"));
    }
    unsigned char expected[OTA_HASH_SIZE];
    for (size_t i = 0; i < hash_len; i += 2) {
        unsigned char high = (unsigned char)hash[i];
        unsigned char low = (unsigned char)hash[i + 1];
        if (!isxdigit(high) || !isxdigit(low)) {
            mp_raise_ValueError(MP_ERROR_TEXT("SHA-256 must contain 64 hexadecimal characters"));
        }
        high = isdigit(high) ? high - '0' : (unsigned char)(tolower(high) - 'a' + 10);
        low = isdigit(low) ? low - '0' : (unsigned char)(tolower(low) - 'a' + 10);
        expected[i / 2] = (high << 4) | low;
    }
    const esp_partition_t *partition = esp_ota_get_next_update_partition(NULL);
    if (partition == NULL || partition == esp_ota_get_running_partition()) {
        mp_raise_msg(&mp_type_OSError, MP_ERROR_TEXT("no inactive OTA partition"));
    }
    if ((size_t)length > partition->size) {
        mp_raise_ValueError(MP_ERROR_TEXT("firmware exceeds OTA partition"));
    }

    xSemaphoreTake(ota_mutex, portMAX_DELAY);
    if (strcmp(ota_state, "idle") != 0 && strcmp(ota_state, "failed") != 0) {
        xSemaphoreGive(ota_mutex);
        return mp_const_false;
    }
    ota_state = "starting";
    ota_error[0] = '\0';
    ota_bytes = 0;
    ota_total = (unsigned long)length;
    xSemaphoreGive(ota_mutex);

    ota_partition = partition;
    ota_has_hash = hash_len != 0;
    if (ota_has_hash) {
        memcpy(ota_expected_hash, expected, sizeof(expected));
    }
    mbedtls_sha256_init(&ota_sha);
    ota_sha_initialized = true;
    if (mbedtls_sha256_starts(&ota_sha, 0) != 0) {
        ota_fail("Cannot initialize SHA-256", ESP_FAIL);
        mp_raise_msg(&mp_type_OSError, MP_ERROR_TEXT("cannot initialize SHA-256"));
    }
    esp_err_t err = esp_ota_begin(partition, (size_t)length, &ota_handle);
    if (err != ESP_OK) {
        ota_fail("Cannot begin OTA write", err);
        mp_raise_msg(&mp_type_OSError, MP_ERROR_TEXT("cannot begin OTA write"));
    }
    ota_open = true;
    ota_set_state("uploading", NULL);
    return mp_const_true;
}
static MP_DEFINE_CONST_FUN_OBJ_2(ota_begin_obj, ota_begin);

static mp_obj_t ota_write(mp_obj_t data_in) {
    mp_buffer_info_t data;
    mp_get_buffer_raise(data_in, &data, MP_BUFFER_READ);
    if (!ota_open) {
        mp_raise_msg(&mp_type_OSError, MP_ERROR_TEXT("no OTA upload in progress"));
    }
    if (data.len == 0 || data.len > ota_total - ota_bytes) {
        ota_fail("Invalid firmware upload size", ESP_ERR_INVALID_SIZE);
        mp_raise_ValueError(MP_ERROR_TEXT("invalid firmware upload size"));
    }
    if (mbedtls_sha256_update(&ota_sha, data.buf, data.len) != 0) {
        ota_fail("SHA-256 update failed", ESP_FAIL);
        mp_raise_msg(&mp_type_OSError, MP_ERROR_TEXT("SHA-256 update failed"));
    }
    esp_err_t err = esp_ota_write(ota_handle, data.buf, data.len);
    if (err != ESP_OK) {
        ota_fail("Firmware write failed", err);
        mp_raise_msg(&mp_type_OSError, MP_ERROR_TEXT("firmware write failed"));
    }
    xSemaphoreTake(ota_mutex, portMAX_DELAY);
    ota_bytes += data.len;
    xSemaphoreGive(ota_mutex);
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_1(ota_write_obj, ota_write);

static void ota_reboot_task(void *arg) {
    (void)arg;
    vTaskDelay(pdMS_TO_TICKS(2000));
    esp_restart();
}

static mp_obj_t ota_finish(void) {
    if (!ota_open) {
        mp_raise_msg(&mp_type_OSError, MP_ERROR_TEXT("no OTA upload in progress"));
    }
    if (ota_bytes != ota_total) {
        ota_fail("Firmware upload incomplete", ESP_ERR_INVALID_SIZE);
        mp_raise_ValueError(MP_ERROR_TEXT("firmware upload incomplete"));
    }
    ota_set_state("verifying", NULL);
    unsigned char digest[OTA_HASH_SIZE];
    if (mbedtls_sha256_finish(&ota_sha, digest) != 0) {
        ota_fail("SHA-256 calculation failed", ESP_FAIL);
        mp_raise_msg(&mp_type_OSError, MP_ERROR_TEXT("SHA-256 calculation failed"));
    }
    if (ota_has_hash && memcmp(digest, ota_expected_hash, sizeof(digest)) != 0) {
        ota_fail("SHA-256 mismatch", ESP_FAIL);
        mp_raise_ValueError(MP_ERROR_TEXT("SHA-256 mismatch"));
    }
    esp_err_t err = esp_ota_end(ota_handle);
    ota_open = false;
    if (err != ESP_OK) {
        ota_fail("Firmware image validation failed", err);
        mp_raise_msg(&mp_type_OSError, MP_ERROR_TEXT("firmware image validation failed"));
    }
    ota_release();
    err = esp_ota_set_boot_partition(ota_partition);
    if (err != ESP_OK) {
        ota_fail("Cannot select OTA boot partition", err);
        mp_raise_msg(&mp_type_OSError, MP_ERROR_TEXT("cannot select OTA boot partition"));
    }
    ota_set_state("rebooting", NULL);
    printf("OTA: image verified; restarting\n");
    if (xTaskCreate(ota_reboot_task, "ota_reboot", 2048, NULL, 5, NULL) != pdPASS) {
        printf("OTA: cannot schedule reboot; restarting immediately\n");
        esp_restart();
    }
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_0(ota_finish_obj, ota_finish);

static mp_obj_t ota_abort(void) {
    if (ota_open || ota_sha_initialized) {
        ota_fail("Firmware upload interrupted", ESP_FAIL);
    }
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_0(ota_abort_obj, ota_abort);

static mp_obj_t ota_status(void) {
    char state[24];
    char error[sizeof(ota_error)];
    unsigned long bytes;
    unsigned long total;
    xSemaphoreTake(ota_mutex, portMAX_DELAY);
    snprintf(state, sizeof(state), "%s", ota_state);
    snprintf(error, sizeof(error), "%s", ota_error);
    bytes = ota_bytes;
    total = ota_total;
    xSemaphoreGive(ota_mutex);
    mp_obj_t result[] = {
        mp_obj_new_str(state, strlen(state)),
        mp_obj_new_str(error, strlen(error)),
        mp_obj_new_int_from_uint(bytes),
        mp_obj_new_int_from_uint(total),
    };
    return mp_obj_new_tuple(4, result);
}
static MP_DEFINE_CONST_FUN_OBJ_0(ota_status_obj, ota_status);

static mp_obj_t ota_confirm(void) {
    const esp_partition_t *running = esp_ota_get_running_partition();
    esp_ota_img_states_t state;
    esp_err_t err = esp_ota_get_state_partition(running, &state);
    if (err == ESP_ERR_NOT_FOUND) {
        return mp_const_none;
    }
    if (err == ESP_OK && state == ESP_OTA_IMG_PENDING_VERIFY) {
        err = esp_ota_mark_app_valid_cancel_rollback();
        if (err == ESP_OK) {
            printf("OTA: runtime self-check passed; firmware confirmed\n");
        }
    }
    if (err != ESP_OK) {
        printf("OTA: firmware confirmation failed: %s\n", esp_err_to_name(err));
        mp_raise_OSError(MP_EIO);
    }
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_0(ota_confirm_obj, ota_confirm);

static const mp_rom_map_elem_t ota_module_globals_table[] = {
    { MP_ROM_QSTR(MP_QSTR___name__), MP_ROM_QSTR(MP_QSTR__yuanyuan_ota) },
    { MP_ROM_QSTR(MP_QSTR_begin), MP_ROM_PTR(&ota_begin_obj) },
    { MP_ROM_QSTR(MP_QSTR_write), MP_ROM_PTR(&ota_write_obj) },
    { MP_ROM_QSTR(MP_QSTR_finish), MP_ROM_PTR(&ota_finish_obj) },
    { MP_ROM_QSTR(MP_QSTR_abort), MP_ROM_PTR(&ota_abort_obj) },
    { MP_ROM_QSTR(MP_QSTR_status), MP_ROM_PTR(&ota_status_obj) },
    { MP_ROM_QSTR(MP_QSTR_confirm), MP_ROM_PTR(&ota_confirm_obj) },
    { MP_ROM_QSTR(MP_QSTR_start_time_sync), MP_ROM_PTR(&ota_start_time_sync_obj) },
};
static MP_DEFINE_CONST_DICT(ota_module_globals, ota_module_globals_table);
const mp_obj_module_t yuanyuan_ota_module = {
    .base = { &mp_type_module },
    .globals = (mp_obj_dict_t *)&ota_module_globals,
};
MP_REGISTER_MODULE(MP_QSTR__yuanyuan_ota, yuanyuan_ota_module);

