#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "esp_app_desc.h"
#include "components/yy_display/service.h"
#include "driver/uart.h"
#include "esp_chip_info.h"
#include "esp_console.h"
#include "esp_err.h"
#include "esp_flash.h"
#include "esp_heap_caps.h"
#include "esp_netif.h"
#include "esp_idf_version.h"
#include "esp_psram.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "genhdr/mpversion.h"
#include "py/runtime.h"
#include "py/stream.h"
#include "py/mphal.h"
#include "py/mpthread.h"

void yuanyuan_ota_init(void);

#define SCRIPT_PATH_SIZE 192
#define WIFI_SSID_SIZE 33
#define WIFI_PASSWORD_SIZE 65
#define IPV4_ADDRESS_SIZE 16

typedef enum {
    PYTHON_STARTING,
    PYTHON_READY,
    PYTHON_QUEUED,
    PYTHON_RUNNING,
} python_state_t;

typedef struct {
    enum {
        REQUEST_SCRIPT, REQUEST_WIFI, REQUEST_APP_START, REQUEST_APP_LIST,
        REQUEST_APP_STATUS, REQUEST_APP_STOP
    } type;
    union {
        char path[SCRIPT_PATH_SIZE];
        uint32_t app_id;
        struct {
            char ssid[WIFI_SSID_SIZE];
            char password[WIFI_PASSWORD_SIZE];
            bool is_static;
            char addresses[4][IPV4_ADDRESS_SIZE];
        } wifi;
    };
} script_request_t;

static QueueHandle_t script_queue;
static SemaphoreHandle_t state_mutex;
static python_state_t python_state = PYTHON_STARTING;

static int command_status(int argc, char **argv) {
    (void)argv;
    if (argc != 1) {
        printf("Usage: status\n");
        return 1;
    }
    static const char *const names[] = {"starting", "ready", "queued", "running"};
    xSemaphoreTake(state_mutex, portMAX_DELAY);
    python_state_t state = python_state;
    xSemaphoreGive(state_mutex);
    printf("MicroPython: %s\n", names[state]);
    return 0;
}

static int command_resources(int argc, char **argv) {
    (void)argv;
    if (argc != 1) {
        printf("Usage: resources\n");
        return 1;
    }
    const uint32_t internal = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
    const uint32_t external = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
    printf("Internal RAM free/largest/minimum: %lu / %lu / %lu bytes\n",
        (unsigned long)heap_caps_get_free_size(internal), (unsigned long)heap_caps_get_largest_free_block(internal),
        (unsigned long)heap_caps_get_minimum_free_size(internal));
    printf("PSRAM free/largest/minimum: %lu / %lu / %lu bytes\n",
        (unsigned long)heap_caps_get_free_size(external), (unsigned long)heap_caps_get_largest_free_block(external),
        (unsigned long)heap_caps_get_minimum_free_size(external));
    printf("FreeRTOS tasks: %u\n", (unsigned)uxTaskGetNumberOfTasks());
    return 0;
}

static bool queue_request(const script_request_t *request) {
    xSemaphoreTake(state_mutex, portMAX_DELAY);
    bool ready = python_state == PYTHON_READY;
    if (ready) {
        python_state = PYTHON_QUEUED;
    }
    if (!ready) {
        xSemaphoreGive(state_mutex);
        printf("MicroPython is busy; use status to check.\n");
        return false;
    }
    if (xQueueSend(script_queue, request, 0) != pdTRUE) {
        python_state = PYTHON_READY;
        xSemaphoreGive(state_mutex);
        printf("Could not queue Python request.\n");
        return false;
    }
    xSemaphoreGive(state_mutex);
    return true;
}

static int command_run(int argc, char **argv) {
    if (argc != 2 || argv[1][0] != '/' || strlen(argv[1]) >= SCRIPT_PATH_SIZE) {
        printf("Usage: run /absolute/path.py (maximum %d bytes)\n", SCRIPT_PATH_SIZE - 1);
        return 1;
    }
    script_request_t request = { .type = REQUEST_SCRIPT };
    strcpy(request.path, argv[1]);
    if (!queue_request(&request)) {
        return 1;
    }
    printf("Python script queued: %s\n", request.path);
    return 0;
}

static int command_app(int argc, char **argv) {
    script_request_t request = {0};
    if (argc == 3 && strcmp(argv[1], "start") == 0 &&
        argv[2][0] == '/' && strlen(argv[2]) < SCRIPT_PATH_SIZE) {
        request.type = REQUEST_APP_START;
        strcpy(request.path, argv[2]);
    } else if (argc == 2 && strcmp(argv[1], "list") == 0) {
        request.type = REQUEST_APP_LIST;
    } else if (argc == 3 &&
        (strcmp(argv[1], "status") == 0 || strcmp(argv[1], "stop") == 0)) {
        char *end;
        errno = 0;
        unsigned long value = strtoul(argv[2], &end, 10);
        if (errno || !argv[2][0] || *end || argv[2][0] < '0' ||
            argv[2][0] > '9' || value == 0 || value > UINT32_MAX) {
            printf("Application ID must be a positive integer.\n");
            return 1;
        }
        request.type = strcmp(argv[1], "status") == 0 ? REQUEST_APP_STATUS : REQUEST_APP_STOP;
        request.app_id = (uint32_t)value;
    } else {
        printf("Usage: app start /absolute/path.py | app list | app status <id> | app stop <id>\n");
        return 1;
    }
    if (!queue_request(&request)) {
        return 1;
    }
    printf("Application command queued; waiting for result.\n");
    return 0;
}

// Only Python publishes a completed save. Readers take a snapshot under the mutex.
static const char *wifi_save_result = "no result this boot";

static mp_obj_t wifi_save_finished(mp_obj_t success) {
    const char *result = mp_obj_is_true(success) ? "saved" : "failed";
    xSemaphoreTake(state_mutex, portMAX_DELAY);
    wifi_save_result = result;
    xSemaphoreGive(state_mutex);
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_1(wifi_save_finished_obj, wifi_save_finished);

static int command_wifi(int argc, char **argv) {
    if (argc == 2 && strcmp(argv[1], "status") == 0) {
        xSemaphoreTake(state_mutex, portMAX_DELAY);
        const char *result = wifi_save_result;
        xSemaphoreGive(state_mutex);
        printf("Last completed Wi-Fi save: %s\n", result);
        esp_netif_t *sta = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
        esp_netif_ip_info_t info;
        if (sta && esp_netif_is_netif_up(sta) && esp_netif_get_ip_info(sta, &info) == ESP_OK && info.ip.addr) {
            printf("Wi-Fi IP: " IPSTR "\n", IP2STR(&info.ip));
        } else {
            printf("Wi-Fi: no active station IPv4 address\n");
        }
        return 0;
    }
    bool is_static = argc == 9 && strcmp(argv[4], "static") == 0;
    bool is_dhcp = argc == 5 && strcmp(argv[4], "dhcp") == 0;
    if ((!is_static && !is_dhcp) || strcmp(argv[1], "set") != 0) {
        printf("Usage: wifi set <ssid> <password> dhcp\n");
        printf("       wifi set <ssid> <password> static <ip> <netmask> <gateway> <dns>\n");
        return 1;
    }
    size_t ssid_len = strlen(argv[2]);
    size_t password_len = strlen(argv[3]);
    if (ssid_len == 0 || ssid_len >= WIFI_SSID_SIZE || password_len >= WIFI_PASSWORD_SIZE) {
        printf("SSID must be 1-32 bytes; password must be at most 64 bytes.\n");
        return 1;
    }
    script_request_t request = { .type = REQUEST_WIFI };
    strcpy(request.wifi.ssid, argv[2]);
    strcpy(request.wifi.password, argv[3]);
    request.wifi.is_static = is_static;
    if (is_static) {
        for (size_t i = 0; i < 4; ++i) {
            if (strlen(argv[5 + i]) >= IPV4_ADDRESS_SIZE) {
                printf("Invalid IPv4 address.\n");
                return 1;
            }
            strcpy(request.wifi.addresses[i], argv[5 + i]);
        }
    }
    if (!queue_request(&request)) {
        return 1;
    }
    printf("Wi-Fi configuration queued; waiting for save result.\n");
    return 0;
}

static mp_obj_t next_script(void) {
    if (xTaskGetCurrentTaskHandle() != mp_main_task_handle) {
        mp_raise_msg(&mp_type_RuntimeError, MP_ERROR_TEXT("script service must run on the main Python task"));
    }
    xSemaphoreTake(state_mutex, portMAX_DELAY);
    if (python_state != PYTHON_QUEUED) {
        python_state = PYTHON_READY;
    }
    xSemaphoreGive(state_mutex);
    script_request_t request;
    for (;;) {
        MP_THREAD_GIL_EXIT();
        BaseType_t received = xQueueReceive(script_queue, &request, pdMS_TO_TICKS(20));
        MP_THREAD_GIL_ENTER();
        if (received == pdTRUE) {
            xSemaphoreTake(state_mutex, portMAX_DELAY);
            python_state = PYTHON_RUNNING;
            xSemaphoreGive(state_mutex);
            if (request.type == REQUEST_SCRIPT) {
                return mp_obj_new_str(request.path, strlen(request.path));
            }
            if (request.type != REQUEST_WIFI) {
                const char *action = request.type == REQUEST_APP_START ? "start" :
                    request.type == REQUEST_APP_LIST ? "list" :
                    request.type == REQUEST_APP_STATUS ? "status" : "stop";
                mp_obj_t items[3] = {
                    mp_obj_new_str("app", 3),
                    mp_obj_new_str(action, strlen(action)),
                    mp_const_none,
                };
                if (request.type == REQUEST_APP_START) {
                    items[2] = mp_obj_new_str(request.path, strlen(request.path));
                } else if (request.type != REQUEST_APP_LIST) {
                    items[2] = mp_obj_new_int_from_uint(request.app_id);
                }
                return mp_obj_new_tuple(3, items);
            }
            mp_obj_t items[8] = {
                mp_obj_new_str("wifi", 4),
                mp_obj_new_str(request.wifi.ssid, strlen(request.wifi.ssid)),
                mp_obj_new_str(request.wifi.password, strlen(request.wifi.password)),
                mp_obj_new_str(request.wifi.is_static ? "static" : "dhcp",
                    request.wifi.is_static ? 6 : 4),
            };
            for (size_t i = 0; i < 4; ++i) {
                items[4 + i] = mp_obj_new_str(request.wifi.addresses[i],
                    strlen(request.wifi.addresses[i]));
            }
            return mp_obj_new_tuple(8, items);
        }
        MICROPY_EVENT_POLL_HOOK
    }
}
static MP_DEFINE_CONST_FUN_OBJ_0(next_script_obj, next_script);

static const mp_rom_map_elem_t module_globals_table[] = {
    { MP_ROM_QSTR(MP_QSTR___name__), MP_ROM_QSTR(MP_QSTR__yuanyuan) },
    { MP_ROM_QSTR(MP_QSTR_next_script), MP_ROM_PTR(&next_script_obj) },
    { MP_ROM_QSTR(MP_QSTR_wifi_save_finished), MP_ROM_PTR(&wifi_save_finished_obj) },
};
static MP_DEFINE_CONST_DICT(module_globals, module_globals_table);
const mp_obj_module_t yuanyuan_module = {
    .base = { &mp_type_module },
    .globals = (mp_obj_dict_t *)&module_globals,
};
MP_REGISTER_MODULE(MP_QSTR__yuanyuan, yuanyuan_module);

static mp_uint_t console_stream_read(mp_obj_t self, void *buf, mp_uint_t size, int *errcode) {
    (void)self;
    (void)buf;
    (void)size;
    *errcode = MP_EAGAIN;
    return MP_STREAM_ERROR;
}

static mp_uint_t console_stream_write(mp_obj_t self, const void *buf, mp_uint_t size, int *errcode) {
    (void)self;
    // The ESP-IDF console has already installed this UART's driver.
    int written = uart_write_bytes(CONFIG_ESP_CONSOLE_UART_NUM, buf, size);
    if (written < 0) {
        *errcode = MP_EIO;
        return MP_STREAM_ERROR;
    }
    return written;
}

static mp_uint_t console_stream_ioctl(mp_obj_t self, mp_uint_t request, uintptr_t arg, int *errcode) {
    (void)self;
    if (request == MP_STREAM_POLL) {
        return arg & MP_STREAM_POLL_WR;
    }
    *errcode = MP_EINVAL;
    return MP_STREAM_ERROR;
}

static const mp_stream_p_t console_stream_protocol = {
    .read = console_stream_read,
    .write = console_stream_write,
    .ioctl = console_stream_ioctl,
    .is_text = true,
};
static MP_DEFINE_CONST_OBJ_TYPE(
    console_stream_type, MP_QSTR_ConsoleStream, MP_TYPE_FLAG_NONE,
    protocol, &console_stream_protocol
    );
static const mp_obj_base_t console_stream = { &console_stream_type };

void console_python_init(void) {
    MP_STATE_VM(dupterm_objs[0]) = MP_OBJ_FROM_PTR(&console_stream);
}

void console_python_deinit(void) {
    yy_display_reset();
    xSemaphoreTake(state_mutex, portMAX_DELAY);
    python_state = PYTHON_STARTING;
    script_request_t request;
    while (xQueueReceive(script_queue, &request, 0) == pdTRUE) {
        if (request.type == REQUEST_SCRIPT) {
            printf("Python reset; cancelled queued script: %s\n", request.path);
        } else if (request.type == REQUEST_WIFI) {
            printf("Python reset; cancelled queued Wi-Fi configuration.\n");
        } else {
            printf("Python reset; cancelled queued application command.\n");
        }
    }
    xSemaphoreGive(state_mutex);
}

static void print_startup_info(void) {
    const esp_app_desc_t *app = esp_app_get_description();
    esp_chip_info_t chip;
    esp_chip_info(&chip);

    printf("\n========== BIOS INFO ==========\n");
    printf("Board: %s (configured)\n", MICROPY_HW_BOARD_NAME);
    if (app->date[0] && app->time[0]) {
        printf("Build: %s %s\n", app->date, app->time);
    } else {
        printf("Build: time unavailable\n");
    }
    printf("Build host: %s\n", BOARD_BUILD_HOST);
    printf("ESP-IDF: %s (%s)\n", esp_get_idf_version(), BOARD_IDF_COMMIT);
    printf("MicroPython: %s (%s)\n", MICROPY_GIT_TAG, MICROPY_GIT_HASH);
    printf("FreeRTOS: %s (ESP-IDF)\n", tskKERNEL_VERSION_NUMBER);
    printf("Chip: %s, rev %u.%u, %u cores\n",
        chip.model == CHIP_ESP32S3 ? "ESP32-S3" : "unknown",
        (unsigned)(chip.revision / 100), (unsigned)(chip.revision % 100),
        (unsigned)chip.cores);

    uint32_t flash_size;
    esp_err_t result = esp_flash_get_physical_size(NULL, &flash_size);
    if (result == ESP_OK) {
        printf("Flash: %" PRIu32 " bytes\n", flash_size);
    } else {
        printf("Flash: unavailable (%s)\n", esp_err_to_name(result));
    }
    #if CONFIG_SPIRAM
    size_t psram_size = esp_psram_get_size();
    if (psram_size) {
        printf("PSRAM: %lu bytes\n", (unsigned long)psram_size);
    } else {
        printf("PSRAM: unavailable\n");
    }
    #else
    printf("PSRAM: disabled\n");
    #endif
    printf("===============================\n");
}

void board_startup(void) {
    boardctrl_startup();
    yy_display_start();
    print_startup_info();
    script_queue = xQueueCreate(1, sizeof(script_request_t));
    state_mutex = xSemaphoreCreateMutex();
    ESP_ERROR_CHECK(script_queue && state_mutex ? ESP_OK : ESP_ERR_NO_MEM);

    yuanyuan_ota_init();

    esp_console_repl_t *repl = NULL;
    esp_console_repl_config_t config = ESP_CONSOLE_REPL_CONFIG_DEFAULT();
    config.prompt = "yuanyuan>";
    esp_console_dev_uart_config_t uart_config = ESP_CONSOLE_DEV_UART_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_console_new_repl_uart(&uart_config, &config, &repl));
    const esp_console_cmd_t status = {
        .command = "status", .help = "Show MicroPython state", .func = command_status,
    };
    const esp_console_cmd_t resources = {
        .command = "resources", .help = "Show RAM and FreeRTOS task usage",
        .func = command_resources,
    };
    const esp_console_cmd_t run = {
        .command = "run", .help = "Queue an absolute Python script path",
        .hint = "/path.py", .func = command_run,
    };
    const esp_console_cmd_t wifi = {
        .command = "wifi", .help = "Save Wi-Fi settings for the next boot",
        .hint = "status | set <ssid> <password> dhcp|static ...", .func = command_wifi,
    };
    const esp_console_cmd_t app = {
        .command = "app", .help = "Manage Python applications",
        .hint = "start|list|status|stop ...", .func = command_app,
    };
    ESP_ERROR_CHECK(esp_console_cmd_register(&status));
    ESP_ERROR_CHECK(esp_console_cmd_register(&resources));
    ESP_ERROR_CHECK(esp_console_cmd_register(&run));
    ESP_ERROR_CHECK(esp_console_cmd_register(&wifi));
    ESP_ERROR_CHECK(esp_console_cmd_register(&app));
    ESP_ERROR_CHECK(esp_console_start_repl(repl));
}
