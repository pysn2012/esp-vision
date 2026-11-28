# SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
#
# SPDX-License-Identifier: Apache-2.0

set(ESP_VISION_ENABLE_BARCODE OFF)
set(ESP_VISION_ENABLE_CAMERA_IPA_CONTROL OFF)
set(ESP_VISION_USE_BOARD_MANAGER ON)
set(ESP_VISION_BOARD_MANAGER_SETUP_SOURCES
    "${ESP_VISION_BOARD_DIR}/bmgr/setup_device.c"
)
set(ESP_VISION_BOARD_MANAGER_EXTRA_COMPONENTS
    espressif__esp_lcd_st7123
    espressif__esp_io_expander
    espressif__esp_io_expander_pi4ioe5v6408
)
list(APPEND IDF_COMPONENTS esp_driver_ppa esp_mm)
