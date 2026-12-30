#ifndef MICROPY_HW_BOARD_NAME
#define MICROPY_HW_BOARD_NAME "UNIHIKER-K10"
#endif

#ifndef MICROPY_HW_MCU_NAME
#define MICROPY_HW_MCU_NAME "ESP32S3"
#endif

#define MICROPY_HW_USB_MANUFACTURER_STRING "ESP-VISION"
#define MICROPY_HW_USB_PRODUCT_FS_STRING "ESP-VISION " MICROPY_HW_BOARD_NAME
#define MICROPY_HW_ENABLE_USBDEV (1)
#define MICROPY_HW_USB_CDC (1)
#define MICROPY_HW_USB_CDC_DTR_RTS_BOOTLOADER (1)
// Present the software reset protocol as USB-Serial/JTAG so esptool selects
// its USBJTAGSerialReset sequence. This OTG device does not expose JTAG.
#define MICROPY_HW_USB_PID (0x1001)
#define MICROPY_HW_ESP_USB_SERIAL_JTAG (0)
#define MICROPY_HW_ENABLE_USB_RUNTIME_DEVICE (0)
// The K10 exposes USB-C only; keep the REPL on TinyUSB CDC.
#define MICROPY_HW_ENABLE_UART_REPL (0)

#define MICROPY_HW_USB_MSC (1)
// Keep the K10 composite to CDC + MSC. UVC is not part of this bring-up and
// would otherwise default to enabled in shared/tinyusb/tusb_config.h.
#define MICROPY_HW_USB_UVC (0)
#define MICROPY_HW_USB_MSC_INTERFACE_STRING "UNIHIKER K10 Flash"
#define MICROPY_HW_USB_MSC_INQUIRY_VENDOR_STRING "ESPVIS"
#define MICROPY_HW_USB_MSC_INQUIRY_REVISION_STRING "1.00"

#define MICROPY_PY_ESPNOW (0)
#define MICROPY_HW_ENABLE_SDCARD (0)
#define MICROPY_PY_BLUETOOTH (0)

#ifndef MICROPY_PY_NETWORK_WLAN
#define MICROPY_PY_NETWORK_WLAN (1)
#endif
