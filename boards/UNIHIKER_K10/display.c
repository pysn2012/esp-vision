/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "boardconfig.h"
#include "driver/i2c.h"
#include "driver/spi_master.h"
#include "esp_check.h"
#include "esp_lcd_ili9341.h"
#include "esp_lcd_panel_interface.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "k10_board.h"

/*
 * UNIHIKER K10 display backend.
 *
 * The panel is an ILI9341 (240x320, portrait) on SPI2. Its reset is wired to
 * an RC delay, not a GPIO, and the backlight is switched by the PCA9555-
 * compatible I/O expander at 0x20 instead of a PWM channel. The expander also
 * gates camera power/reset, so the shared I2C0 setup lives here and is reused
 * by the camera backend.
 */

static const char *TAG = "k10_display";

#define K10_I2C_TIMEOUT_MS          (100)
#define K10_EXPANDER_REG_OUTPUT     (0x02)
#define K10_EXPANDER_REG_CONFIG     (0x06)
#define K10_EXPANDER_OUTPUT_MASK    0x03

#define K10_LCD_BL                  (1 << 0)    /* P00 */
#define K10_CAMERA_RST              (1 << 1)    /* P01 */

/* ILI9341 command bytes */
#define ILI9341_CMD_CASET           0x2A  /* Column Address Set */
#define ILI9341_CMD_RASET           0x2B  /* Row Address Set */
#define ILI9341_CMD_RAMWR           0x2C  /* Memory Write */
#define ILI9341_CMD_MADCTL          0x36  /* Memory Access Control */
#define ILI9341_CMD_COLMOD          0x3A  /* Pixel Format */
#define ILI9341_CMD_SLPOUT          0x11  /* Sleep Out */
#define ILI9341_CMD_DISPON          0x29  /* Display On */

/* MADCTL bits */
#define ILI9341_MADCTL_MY           0x80  /* Row Address Order (Top to Bottom) */
#define ILI9341_MADCTL_MX           0x40  /* Column Address Order (Left to Right) */
#define ILI9341_MADCTL_MV           0x20  /* Row/Column Exchange */
#define ILI9341_MADCTL_ML           0x10  /* Vertical Refresh Order */
#define ILI9341_MADCTL_BGR          0x08  /* RGB/BGR Order */
#define ILI9341_MADCTL_MH           0x04  /* Horizontal Refresh Order */

/* Max SPI transfer size per transaction (32 KiB = safe for DMA) */
#define K10_MAX_CHUNK_BYTES         (32 * 1024)

static bool s_i2c_ready;
static bool s_expander_ready;
static bool s_spi_ready;
static uint8_t s_expander_output;

static esp_lcd_panel_io_handle_t s_panel_io;
static esp_lcd_panel_t *s_panel;
static esp_err_t (*s_panel_draw_bitmap)(esp_lcd_panel_t *panel,
                                        int x_start,
                                        int y_start,
                                        int x_end,
                                        int y_end,
                                        const void *color_data);

static esp_err_t k10_i2c_init(void)
{
    if (s_i2c_ready) {
        return ESP_OK;
    }

    const i2c_config_t config = {
        .mode = I2C_MODE_MASTER,
        .sda_io_num = ESP_VISION_K10_I2C_SDA_PIN,
        .scl_io_num = ESP_VISION_K10_I2C_SCL_PIN,
        .sda_pullup_en = GPIO_PULLUP_ENABLE,
        .scl_pullup_en = GPIO_PULLUP_ENABLE,
        .master.clk_speed = ESP_VISION_K10_I2C_FREQ,
    };

    ESP_RETURN_ON_ERROR(i2c_param_config((i2c_port_t)ESP_VISION_K10_I2C_PORT, &config),
                        TAG, "configure I2C%d failed", ESP_VISION_K10_I2C_PORT);
    esp_err_t err = i2c_driver_install((i2c_port_t)ESP_VISION_K10_I2C_PORT,
                                       I2C_MODE_MASTER, 0, 0, 0);
    if ((err != ESP_OK) && (err != ESP_ERR_INVALID_STATE)) {
        ESP_LOGE(TAG, "install I2C%d failed: %s", ESP_VISION_K10_I2C_PORT, esp_err_to_name(err));
        return err;
    }

    s_i2c_ready = true;
    return ESP_OK;
}

static esp_err_t k10_expander_read(uint8_t reg, uint8_t *value)
{
    return i2c_master_write_read_device((i2c_port_t)ESP_VISION_K10_I2C_PORT,
                                        ESP_VISION_K10_EXPANDER_ADDR,
                                        &reg, 1, value, 1,
                                        pdMS_TO_TICKS(K10_I2C_TIMEOUT_MS));
}

static esp_err_t k10_expander_write(uint8_t reg, uint8_t value)
{
    const uint8_t buffer[2] = {reg, value};

    return i2c_master_write_to_device((i2c_port_t)ESP_VISION_K10_I2C_PORT,
                                      ESP_VISION_K10_EXPANDER_ADDR,
                                      buffer, sizeof(buffer),
                                      pdMS_TO_TICKS(K10_I2C_TIMEOUT_MS));
}

/* PCA9555 register 0x2A controls audio amplifier enable (vendor-specific).
 * Write 0x00 to disable amplifier and eliminate startup noise. */
#define K10_EXPANDER_REG_AMP_CTRL     (0x2A)

static esp_err_t k10_expander_init(void)
{
    if (s_expander_ready) {
        return ESP_OK;
    }

    ESP_RETURN_ON_ERROR(k10_i2c_init(), TAG, "I2C init failed");

    uint8_t config = 0;
    uint8_t output = 0;
    ESP_RETURN_ON_ERROR(k10_expander_read(K10_EXPANDER_REG_CONFIG, &config),
                        TAG, "read expander config failed");
    ESP_RETURN_ON_ERROR(k10_expander_read(K10_EXPANDER_REG_OUTPUT, &output),
                        TAG, "read expander output failed");

    /* The expander defaults to inputs. Drive P00 (backlight) and P01 (camera
     * power/reset) as outputs. Keep the backlight off during bring-up. */
    const uint8_t new_config = (uint8_t)(config & (uint8_t)~K10_EXPANDER_OUTPUT_MASK);
    if (new_config != config) {
        ESP_RETURN_ON_ERROR(k10_expander_write(K10_EXPANDER_REG_CONFIG, new_config),
                            TAG, "configure expander direction failed");
    }

    /* Assert camera reset, then release it after the sensor's minimum reset
     * low time. The K10 vendor firmware waits 100 ms before touching SCCB. */
    output = (uint8_t)(output & (uint8_t)~K10_CAMERA_RST);
    ESP_RETURN_ON_ERROR(k10_expander_write(K10_EXPANDER_REG_OUTPUT, output),
                        TAG, "assert camera reset failed");
    vTaskDelay(pdMS_TO_TICKS(10));

    output = (uint8_t)(output | K10_CAMERA_RST);
    ESP_RETURN_ON_ERROR(k10_expander_write(K10_EXPANDER_REG_OUTPUT, output),
                        TAG, "release camera reset failed");
    vTaskDelay(pdMS_TO_TICKS(100));

    /* Disable audio amplifier (vendor register 0x2A) to kill startup noise. */
    (void)k10_expander_write(K10_EXPANDER_REG_AMP_CTRL, 0x00);

    s_expander_output = output;
    s_expander_ready = true;
    return ESP_OK;
}

esp_err_t esp_vision_k10_board_init(void)
{
    return k10_expander_init();
}

esp_err_t esp_vision_k10_camera_reset(void)
{
    ESP_RETURN_ON_ERROR(esp_vision_k10_board_init(), TAG, "board init failed");

    const uint8_t output = (uint8_t)(s_expander_output & (uint8_t)~K10_CAMERA_RST);
    ESP_RETURN_ON_ERROR(k10_expander_write(K10_EXPANDER_REG_OUTPUT, output),
                        TAG, "assert camera reset failed");
    vTaskDelay(pdMS_TO_TICKS(10));
    s_expander_output = (uint8_t)(output | K10_CAMERA_RST);
    ESP_RETURN_ON_ERROR(k10_expander_write(K10_EXPANDER_REG_OUTPUT, s_expander_output),
                        TAG, "release camera reset failed");
    vTaskDelay(pdMS_TO_TICKS(100));
    return ESP_OK;
}

void esp_vision_k10_backlight_set(bool on)
{
    if (esp_vision_k10_board_init() != ESP_OK) {
        return;
    }

    const uint8_t set = on ? K10_LCD_BL : 0;
    const uint8_t clear = on ? 0 : K10_LCD_BL;
    const uint8_t output = (uint8_t)((s_expander_output | set) & (uint8_t)~clear);
    if (output == s_expander_output) {
        return;
    }
    if (k10_expander_write(K10_EXPANDER_REG_OUTPUT, output) == ESP_OK) {
        s_expander_output = output;
    }
}

esp_err_t esp_vision_board_display_backlight_init(void)
{
    return esp_vision_k10_board_init();
}

void esp_vision_board_display_set_backlight(uint32_t backlight)
{
    esp_vision_k10_backlight_set(backlight > 0);
}

static void k10_swap_rgb565(uint16_t *pixels, size_t count)
{
    for (size_t i = 0; i < count; i++) {
        pixels[i] = (uint16_t)((pixels[i] >> 8) | (pixels[i] << 8));
    }
}

/*
 * Send a single command + optional parameters via panel IO.
 * Uses polling (tx_param) so we wait for completion and get error status.
 */
static esp_err_t k10_panel_send_cmd(esp_lcd_panel_io_handle_t io, uint8_t cmd,
                                    const void *params, size_t param_len)
{
    return esp_lcd_panel_io_tx_param(io, cmd, params, param_len);
}

/*
 * Send pixel data (RAMWR) in checked chunks. Each chunk is sent with
 * esp_lcd_panel_io_tx_color and we wait for it to complete before sending
 * the next. This catches queue/DMA failures that the IDF driver swallows.
 */
static esp_err_t k10_panel_write_color(esp_lcd_panel_io_handle_t io,
                                       const uint16_t *data, size_t total_bytes)
{
    const size_t max_chunk = K10_MAX_CHUNK_BYTES;
    size_t offset = 0;

    while (offset < total_bytes) {
        size_t chunk = (total_bytes - offset > max_chunk) ? max_chunk : (total_bytes - offset);
        esp_err_t ret = esp_lcd_panel_io_tx_color(io, ILI9341_CMD_RAMWR,
                                                  (const void *)((const uint8_t *)data + offset),
                                                  chunk);
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "panel tx_color failed at offset %zu/%zu: %s",
                     offset, total_bytes, esp_err_to_name(ret));
            return ret;
        }
        offset += chunk;
    }
    return ESP_OK;
}

/*
 * Robust board-local draw_bitmap replacement.
 * - Sets window (CASET/RASET) once
 * - Sends pixel data in checked chunks via tx_color
 * - Returns actual error if any chunk fails
 * - Does NOT double-swap bytes here (handled by caller)
 */
static esp_err_t k10_panel_draw_bitmap_robust(esp_lcd_panel_t *panel,
                                              int x_start, int y_start,
                                              int x_end, int y_end,
                                              const void *color_data)
{
    if (s_panel_io == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    const int w = x_end - x_start;
    const int h = y_end - y_start;
    const size_t total_bytes = (size_t)w * (size_t)h * sizeof(uint16_t);

    /* 1. Column Address Set (CASET) */
    uint8_t caset[4] = {
        (uint8_t)(x_start >> 8), (uint8_t)(x_start & 0xFF),
        (uint8_t)((x_end - 1) >> 8), (uint8_t)((x_end - 1) & 0xFF)
    };
    esp_err_t ret = k10_panel_send_cmd(s_panel_io, ILI9341_CMD_CASET, caset, 4);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "CASET failed: %s", esp_err_to_name(ret));
        return ret;
    }

    /* 2. Row Address Set (RASET) */
    uint8_t raset[4] = {
        (uint8_t)(y_start >> 8), (uint8_t)(y_start & 0xFF),
        (uint8_t)((y_end - 1) >> 8), (uint8_t)((y_end - 1) & 0xFF)
    };
    ret = k10_panel_send_cmd(s_panel_io, ILI9341_CMD_RASET, raset, 4);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "RASET failed: %s", esp_err_to_name(ret));
        return ret;
    }

    /* 3. Write pixel data in checked chunks */
    ret = k10_panel_write_color(s_panel_io, (const uint16_t *)color_data, total_bytes);
    if (ret != ESP_OK) {
        return ret;
    }

    return ESP_OK;
}

/*
 * Trampoline that swaps bytes around the robust draw path.
 */
static esp_err_t k10_panel_draw_bitmap(esp_lcd_panel_t *panel,
                                       int x_start, int y_start,
                                       int x_end, int y_end,
                                       const void *color_data)
{
    const size_t count = (size_t)(x_end - x_start) * (size_t)(y_end - y_start);
    uint16_t *pixels = (uint16_t *)(uintptr_t)color_data;

#if ESP_VISION_LCD_SWAP_BYTES
    k10_swap_rgb565(pixels, count);
#endif

    esp_err_t ret = k10_panel_draw_bitmap_robust(panel, x_start, y_start, x_end, y_end, color_data);

#if ESP_VISION_LCD_SWAP_BYTES
    k10_swap_rgb565(pixels, count);
#else
    (void)pixels;
    (void)count;
#endif

    return ret;
}

static esp_err_t k10_panel_init_sequence(esp_lcd_panel_io_handle_t io)
{
    /* Vendor ili9xxx.py init sequence (rot=2, BGR|MY|MX = 0xC8) */
    struct {
        uint8_t cmd;
        uint8_t data[16];
        uint8_t len;
        uint16_t delay_ms;
    } init_cmds[] = {
        {0xCF, {0x00, 0xC1, 0x30}, 3, 0},
        {0xED, {0x64, 0x03, 0x12, 0x81}, 4, 0},
        {0xE8, {0x85, 0x00, 0x78}, 3, 0},
        {0xCB, {0x39, 0x2C, 0x00, 0x34, 0x02}, 5, 0},
        {0xF7, {0x20}, 1, 0},
        {0xEA, {0x00, 0x00}, 2, 0},
        {0xC0, {0x23}, 1, 0},       /* Power Control 1 */
        {0xC1, {0x10}, 1, 0},       /* Power Control 2 */
        {0xC5, {0x3E, 0x28}, 2, 0}, /* VCOM Control 1 */
        {0xC7, {0x86}, 1, 0},       /* VCOM Control 2 */
        {0x36, {0x00}, 1, 0},       /* MADCTL placeholder, overwritten below */
        {0x3A, {0x55}, 1, 0},       /* COLMOD: 16-bit/pixel */
        {0xB1, {0x00, 0x18}, 2, 0}, /* Frame Rate Control */
        {0xB6, {0x08, 0x82, 0x27}, 3, 0}, /* Display Function Control */
        {0xF2, {0x00}, 1, 0},       /* 3Gamma Function Disable */
        {0x26, {0x01}, 1, 0},       /* Gamma Curve Select */
        /* Positive Gamma Correction */
        {0xE0, {0x0F, 0x31, 0x2B, 0x0C, 0x0E, 0x08, 0x4E, 0xF1,
                0x37, 0x07, 0x10, 0x03, 0x0E, 0x09, 0x00}, 15, 0},
        /* Negative Gamma Correction */
        {0xE1, {0x00, 0x0E, 0x14, 0x03, 0x11, 0x07, 0x31, 0xC1,
                0x48, 0x08, 0x0F, 0x0C, 0x31, 0x36, 0x0F}, 15, 0},
    };

    for (size_t i = 0; i < sizeof(init_cmds) / sizeof(init_cmds[0]); i++) {
        esp_err_t ret = k10_panel_send_cmd(io, init_cmds[i].cmd, init_cmds[i].data, init_cmds[i].len);
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "Init cmd 0x%02X failed: %s", init_cmds[i].cmd, esp_err_to_name(ret));
            return ret;
        }
        if (init_cmds[i].delay_ms) {
            vTaskDelay(pdMS_TO_TICKS(init_cmds[i].delay_ms));
        }
    }

    /* SLPOUT + delay */
    esp_err_t ret = k10_panel_send_cmd(io, ILI9341_CMD_SLPOUT, NULL, 0);
    if (ret != ESP_OK) {
        return ret;
    }
    vTaskDelay(pdMS_TO_TICKS(100));

    /* MADCTL: vendor rot=2 => BGR | MY | MX = 0xC8 */
    uint8_t madctl = 0;
    if (ESP_VISION_LCD_MIRROR_Y) madctl |= ILI9341_MADCTL_MY;
    if (ESP_VISION_LCD_MIRROR_X) madctl |= ILI9341_MADCTL_MX;
    if (ESP_VISION_LCD_SWAP_XY)  madctl |= ILI9341_MADCTL_MV;
    if (ESP_VISION_LCD_BGR_ORDER) madctl |= ILI9341_MADCTL_BGR;
    ret = k10_panel_send_cmd(io, ILI9341_CMD_MADCTL, &madctl, 1);
    if (ret != ESP_OK) {
        return ret;
    }
    ESP_LOGI(TAG, "MADCTL set to 0x%02X", madctl);

    /* COLMOD: 16-bit */
    uint8_t colmod = 0x55;
    ret = k10_panel_send_cmd(io, ILI9341_CMD_COLMOD, &colmod, 1);
    if (ret != ESP_OK) {
        return ret;
    }

    /* DISPON */
    ret = k10_panel_send_cmd(io, ILI9341_CMD_DISPON, NULL, 0);
    if (ret != ESP_OK) {
        return ret;
    }

    return ESP_OK;
}

esp_err_t esp_vision_board_display_init_panel(uint32_t width,
                                              uint32_t height,
                                              esp_lcd_panel_io_handle_t *io_handle,
                                              esp_lcd_panel_handle_t *panel_handle)
{
    if ((io_handle == NULL) || (panel_handle == NULL)) {
        return ESP_ERR_INVALID_ARG;
    }
    *io_handle = NULL;
    *panel_handle = NULL;

    if ((width != ESP_VISION_LCD_WIDTH) || (height != ESP_VISION_LCD_HEIGHT)) {
        return ESP_ERR_INVALID_ARG;
    }

    ESP_RETURN_ON_ERROR(esp_vision_k10_board_init(), TAG, "board init failed");

    const spi_bus_config_t bus_config = {
        .mosi_io_num = ESP_VISION_LCD_PIN_MOSI,
        .miso_io_num = -1,
        .sclk_io_num = ESP_VISION_LCD_PIN_CLK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = (int)(width * height * sizeof(uint16_t)),
    };
    esp_err_t err = spi_bus_initialize(ESP_VISION_LCD_SPI_HOST, &bus_config, SPI_DMA_CH_AUTO);
    if ((err != ESP_OK) && (err != ESP_ERR_INVALID_STATE)) {
        ESP_LOGE(TAG, "SPI bus init failed: %s", esp_err_to_name(err));
        return err;
    }
    s_spi_ready = true;

    const esp_lcd_panel_io_spi_config_t io_config = {
        .cs_gpio_num = ESP_VISION_LCD_PIN_CS,
        .dc_gpio_num = ESP_VISION_LCD_PIN_DC,
        .spi_mode = ESP_VISION_LCD_SPI_MODE,
        .pclk_hz = ESP_VISION_LCD_PIXEL_CLOCK_HZ,
        .trans_queue_depth = ESP_VISION_LCD_TRANS_QUEUE_DEPTH,
        .on_color_trans_done = NULL,
        .user_ctx = NULL,
        .lcd_cmd_bits = ESP_VISION_LCD_CMD_BITS,
        .lcd_param_bits = ESP_VISION_LCD_PARAM_BITS,
    };
    esp_lcd_panel_io_handle_t io = NULL;
    esp_err_t ret = esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)ESP_VISION_LCD_SPI_HOST,
                                             &io_config, &io);
    if (ret != ESP_OK) {
        goto fail;
    }

    /* Run vendor init sequence directly on the panel IO (bypasses IDF ili9341 init) */
    ret = k10_panel_init_sequence(io);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Panel init sequence failed: %s", esp_err_to_name(ret));
        esp_lcd_panel_io_del(io);
        goto fail;
    }

    /* Create a minimal panel handle just for the draw_bitmap hook.
     * We don't use the IDF ili9341 panel driver for drawing; we only need
     * a panel_t struct with our robust draw_bitmap. */
    const esp_lcd_panel_dev_config_t panel_config = {
        .reset_gpio_num = ESP_VISION_LCD_PIN_RST,
        .rgb_ele_order = ESP_VISION_LCD_BGR_ORDER ? LCD_RGB_ELEMENT_ORDER_BGR : LCD_RGB_ELEMENT_ORDER_RGB,
        .bits_per_pixel = ESP_VISION_LCD_BPP,
    };
    esp_lcd_panel_handle_t panel = NULL;
    ret = esp_lcd_new_panel_ili9341(io, &panel_config, &panel);
    if (ret != ESP_OK) {
        esp_lcd_panel_io_del(io);
        goto fail;
    }

    /* Initialize the panel (this runs IDF's init which re-sends some commands;
     * harmless but redundant. Keep for compatibility with esp_lcd_panel API.) */
    ret = esp_lcd_panel_init(panel);
    if (ret != ESP_OK) {
        esp_lcd_panel_del(panel);
        esp_lcd_panel_io_del(io);
        goto fail;
    }

    /* Apply mirror/swap/invert via IDF helpers (they resend MADCTL) */
    ret = esp_lcd_panel_swap_xy(panel, ESP_VISION_LCD_SWAP_XY);
    if (ret == ESP_OK) {
        ret = esp_lcd_panel_mirror(panel, ESP_VISION_LCD_MIRROR_X, ESP_VISION_LCD_MIRROR_Y);
    }
    if (ret == ESP_OK) {
        ret = esp_lcd_panel_invert_color(panel, ESP_VISION_LCD_INVERT_COLOR);
    }
    if (ret == ESP_OK) {
        ret = esp_lcd_panel_disp_on_off(panel, true);
    }
    if (ret != ESP_OK) {
        esp_lcd_panel_del(panel);
        esp_lcd_panel_io_del(io);
        goto fail;
    }

    s_panel_io = io;
    s_panel = panel;
    s_panel_draw_bitmap = panel->draw_bitmap;
    panel->draw_bitmap = k10_panel_draw_bitmap;

    *io_handle = io;
    *panel_handle = panel;
    return ESP_OK;

fail:
    if (s_spi_ready) {
        spi_bus_free(ESP_VISION_LCD_SPI_HOST);
        s_spi_ready = false;
    }
    return ret;
}

void esp_vision_board_display_deinit_panel(esp_lcd_panel_io_handle_t io_handle,
                                           esp_lcd_panel_handle_t panel_handle)
{
    esp_vision_k10_backlight_set(false);

    if (panel_handle != NULL) {
        (void)esp_lcd_panel_disp_on_off(panel_handle, false);
        if (panel_handle == s_panel) {
            s_panel->draw_bitmap = s_panel_draw_bitmap;
        }
        (void)esp_lcd_panel_del(panel_handle);
    }
    if (io_handle != NULL) {
        (void)esp_lcd_panel_io_del(io_handle);
    }

    s_panel = NULL;
    s_panel_io = NULL;
    s_panel_draw_bitmap = NULL;

    if (s_spi_ready) {
        (void)spi_bus_free(ESP_VISION_LCD_SPI_HOST);
        s_spi_ready = false;
    }
}