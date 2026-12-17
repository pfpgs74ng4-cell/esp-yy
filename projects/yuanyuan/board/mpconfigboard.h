#define MICROPY_HW_BOARD_NAME "ESP32-S3-DevKitC-1-N32R16V"
#define MICROPY_HW_MCU_NAME "ESP32-S3"
#define MICROPY_HW_ENABLE_UART_REPL (0)
#define MICROPY_HW_ESP_USB_SERIAL_JTAG (0)
#define MICROPY_HW_ENABLE_USBDEV (0)

#define MICROPY_BOARD_STARTUP board_startup
#define MICROPY_PORT_INIT_FUNC console_python_init()
#define MICROPY_PORT_DEINIT_FUNC console_python_deinit()

void board_startup(void);
void console_python_init(void);
void console_python_deinit(void);
