/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <stdbool.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * UNIHIKER K10 shares I2C0 (SCL=48, SDA=47) between the PCA9555-compatible
 * I/O expander at 0x20 and the camera SCCB bus. The expander drives the LCD
 * backlight (P00) and the camera power/reset gate (P01).
 *
 * esp_vision_k10_board_init() installs I2C0 once, configures both expander
 * pins as outputs, powers the camera and releases its reset. It is safe to
 * call from both the display and camera backends.
 */
esp_err_t esp_vision_k10_board_init(void);

/* Pulse the camera reset line low, then release it and wait for the sensor. */
esp_err_t esp_vision_k10_camera_reset(void);

/* The K10 backlight is a switched expander pin, not a PWM channel. */
void esp_vision_k10_backlight_set(bool on);

#ifdef __cplusplus
}
#endif
