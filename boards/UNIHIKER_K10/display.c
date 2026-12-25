/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "boardconfig.h"
#include "driver/gpio.h"
#include "driver/i2c.h"
#include "driver/i2s_std.h"
#include "driver/spi_master.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_lcd_ili9341.h"
#include "esp_lcd_panel_interface.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "k10_board.h"

/*
 * UNIHIKER K10 display backend.
 *
 * The panel is an ILI9341 (240x320, portrait) on SPI2. Its reset is wired to
 * an RC delay, not a GPIO, and the backlight is switched by the PCA9555/
 * XL9555-compatible I/O expander at 0x20 instead of a PWM channel. The
 * expander also gates camera power/reset, so the shared I2C0 setup lives
 * here and is reused by the camera backend.
 *
 * The controller is initialized with the vendor's exact register sequence
 * (Ili9341_hw.config_hw() plus apply_rotation() in the K10 vendor firmware).
 */

static const char *TAG = "k10_display";

#define K10_I2C_TIMEOUT_MS          (100)
#define K10_I2C_MAX_ATTEMPTS        (3)
#define K10_I2C_RETRY_DELAY_MS      (2)
#define K10_EXPANDER_REG_OUTPUT     (0x02)
#define K10_EXPANDER_REG_CONFIG     (0x06)
#define K10_EXPANDER_OUTPUT_MASK    0x03

#define K10_LCD_BL                  (1 << 0)    /* P00 */
#define K10_CAMERA_RST              (1 << 1)    /* P01 */

/* ILI9341 command bytes */
#define ILI9341_CMD_SLPOUT          0x11  /* Sleep Out */
#define ILI9341_CMD_DISPON          0x29  /* Display On */
#define ILI9341_CMD_CASET           0x2A  /* Column Address Set */
#define ILI9341_CMD_RASET           0x2B  /* Row Address Set */
#define ILI9341_CMD_RAMWR           0x2C  /* Memory Write */
#define ILI9341_CMD_MADCTL          0x36  /* Memory Access Control */

/* MADCTL bits */
#define ILI9341_MADCTL_MY           0x80  /* Row Address Order (Top to Bottom) */
#define ILI9341_MADCTL_MX           0x40  /* Column Address Order (Left to Right) */
#define ILI9341_MADCTL_MV           0x20  /* Row/Column Exchange */
#define ILI9341_MADCTL_BGR          0x08  /* RGB/BGR Order */

static bool s_i2c_ready;
static bool s_expander_ready;
static bool s_spi_ready;
static i2s_chan_handle_t s_speaker_i2s;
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
    esp_err_t err = ESP_FAIL;

    for (int attempt = 0; attempt < K10_I2C_MAX_ATTEMPTS; attempt++) {
        err = i2c_master_write_read_device((i2c_port_t)ESP_VISION_K10_I2C_PORT,
                                           ESP_VISION_K10_EXPANDER_ADDR,
                                           &reg, 1, value, 1,
                                           pdMS_TO_TICKS(K10_I2C_TIMEOUT_MS));
        if (err == ESP_OK) {
            return ESP_OK;
        }
        if ((attempt + 1) < K10_I2C_MAX_ATTEMPTS) {
            vTaskDelay(pdMS_TO_TICKS(K10_I2C_RETRY_DELAY_MS));
        }
    }

    ESP_LOGE(TAG, "expander read 0x%02X failed: %s", reg, esp_err_to_name(err));
    return err;
}

static esp_err_t k10_expander_write(uint8_t reg, uint8_t value)
{
    const uint8_t buffer[2] = {reg, value};
    esp_err_t err = ESP_FAIL;

    for (int attempt = 0; attempt < K10_I2C_MAX_ATTEMPTS; attempt++) {
        err = i2c_master_write_to_device((i2c_port_t)ESP_VISION_K10_I2C_PORT,
                                         ESP_VISION_K10_EXPANDER_ADDR,
                                         buffer, sizeof(buffer),
                                         pdMS_TO_TICKS(K10_I2C_TIMEOUT_MS));
        if (err == ESP_OK) {
            return ESP_OK;
        }
        if ((attempt + 1) < K10_I2C_MAX_ATTEMPTS) {
            vTaskDelay(pdMS_TO_TICKS(K10_I2C_RETRY_DELAY_MS));
        }
    }

    ESP_LOGE(TAG, "expander write 0x%02X=0x%02X failed: %s",
             reg, value, esp_err_to_name(err));
    return err;
}

/*
 * Read-modify-write output port 0 (register 0x02). Reading the hardware
 * instead of trusting a cached shadow keeps P02-P07 and the other control
 * bit intact even if another write touched this register.
 */
static esp_err_t k10_expander_update(uint8_t clear_mask,
                                     uint8_t set_mask,
                                     uint8_t *out_value)
{
    uint8_t output = 0;
    ESP_RETURN_ON_ERROR(k10_expander_read(K10_EXPANDER_REG_OUTPUT, &output),
                        TAG, "read expander output failed");
    output = (uint8_t)((output & (uint8_t)~clear_mask) | set_mask);
    ESP_RETURN_ON_ERROR(k10_expander_write(K10_EXPANDER_REG_OUTPUT, output),
                        TAG, "write expander output failed");
    if (out_value != NULL) {
        *out_value = output;
    }
    return ESP_OK;
}

static esp_err_t k10_expander_init(void)
{
    if (s_expander_ready) {
        return ESP_OK;
    }

    ESP_RETURN_ON_ERROR(k10_i2c_init(), TAG, "I2C init failed");

    uint8_t config = 0;
    ESP_RETURN_ON_ERROR(k10_expander_read(K10_EXPANDER_REG_CONFIG, &config),
                        TAG, "read expander config failed");

    /* Drive only P00 (backlight) and P01 (camera power/reset) as outputs;
     * preserve the direction of P02-P07 as the vendor firmware does. */
    const uint8_t new_config = (uint8_t)(config & (uint8_t)~K10_EXPANDER_OUTPUT_MASK);
    if (new_config != config) {
        ESP_RETURN_ON_ERROR(k10_expander_write(K10_EXPANDER_REG_CONFIG, new_config),
                            TAG, "configure expander direction failed");
    }

    /* Keep the backlight off and hold the camera in reset while it settles. */
    ESP_RETURN_ON_ERROR(k10_expander_update(K10_LCD_BL | K10_CAMERA_RST, 0, NULL),
                        TAG, "assert camera reset failed");
    vTaskDelay(pdMS_TO_TICKS(10));

    /* Release camera reset; wait the vendor's 100 ms before SCCB access. */
    uint8_t output = 0;
    ESP_RETURN_ON_ERROR(k10_expander_update(0, K10_CAMERA_RST, &output),
                        TAG, "release camera reset failed");
    vTaskDelay(pdMS_TO_TICKS(100));

    /* Do not add the vendor's 0x2A amplifier write here: the XL9555 rejects
     * that command byte and the following port-0 restore can fail, aborting
     * display initialization. Speaker quieting is handled by
     * k10_speaker_silence() (also called from esp_vision_board_early_init). */

    s_expander_output = output;
    s_expander_ready = true;
    ESP_LOGI(TAG, "expander ready: config=0x%02X output=0x%02X",
             new_config, s_expander_output);
    return ESP_OK;
}

/*
 * Fallback for when the I2S silence stream cannot be created: hold the
 * vendor speaker I2S pins low. This alone does not mute the always-enabled
 * NS4168 amplifier, so it only runs after k10_speaker_silence() fails.
 */
static void k10_speaker_pins_low(void)
{
    const gpio_config_t config = {
        .pin_bit_mask = (1ULL << ESP_VISION_K10_SPEAKER_SCK_PIN) |
                        (1ULL << ESP_VISION_K10_SPEAKER_WS_PIN) |
                        (1ULL << ESP_VISION_K10_SPEAKER_SD_PIN),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    (void)gpio_config(&config);
    gpio_set_level((gpio_num_t)ESP_VISION_K10_SPEAKER_SCK_PIN, 0);
    gpio_set_level((gpio_num_t)ESP_VISION_K10_SPEAKER_WS_PIN, 0);
    gpio_set_level((gpio_num_t)ESP_VISION_K10_SPEAKER_SD_PIN, 0);
}

/*
 * Keep the always-enabled NS4168 speaker amplifier silent.
 *
 * The schematic ties NS4168 CTRL to 3V3 (right channel, never shutdown), so
 * there is no GPIO or expander bit that can disable the amplifier. The
 * vendor Speaker class instead feeds I2S1 BCLK=GPIO0, LRCLK=GPIO38,
 * SDATA=GPIO45. With BCLK/LRCLK stopped the amplifier amplifies floating
 * noise loudly, so keep I2S1 transmitting valid Philips I2S frames carrying
 * only digital zero samples forever. auto_clear makes the TX ISR zero each
 * DMA buffer after it is sent, so no further writes are needed.
 */
static esp_err_t k10_speaker_silence(void)
{
    if (s_speaker_i2s != NULL) {
        return ESP_OK;
    }

    const i2s_chan_config_t chan_config = {
        .id = I2S_NUM_1,
        .role = I2S_ROLE_MASTER,
        .dma_desc_num = 4,
        .dma_frame_num = 240,
        .auto_clear = true, /* alias of auto_clear_after_cb */
    };

    i2s_chan_handle_t tx = NULL;
    esp_err_t err = i2s_new_channel(&chan_config, &tx, NULL);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "speaker I2S channel alloc failed: %s", esp_err_to_name(err));
        k10_speaker_pins_low();
        return err;
    }

    const i2s_std_config_t std_config = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(16000),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT,
                                                        I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = (gpio_num_t)ESP_VISION_K10_SPEAKER_SCK_PIN,
            .ws = (gpio_num_t)ESP_VISION_K10_SPEAKER_WS_PIN,
            .dout = (gpio_num_t)ESP_VISION_K10_SPEAKER_SD_PIN,
            .din = I2S_GPIO_UNUSED,
            .invert_flags = {
                .mclk_inv = false,
                .bclk_inv = false,
                .ws_inv = false,
            },
        },
    };
    err = i2s_channel_init_std_mode(tx, &std_config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "speaker I2S init failed: %s", esp_err_to_name(err));
        (void)i2s_del_channel(tx);
        k10_speaker_pins_low();
        return err;
    }

    /* Large enough to fill all four DMA buffers (4 * 240 stereo frames *
     * 4 bytes = 3840 bytes); preload stops once every descriptor is full. */
    static const uint8_t zero_samples[4096];
    size_t preloaded = 0;
    err = i2s_channel_preload_data(tx, zero_samples, sizeof(zero_samples), &preloaded);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "speaker I2S preload skipped: %s", esp_err_to_name(err));
    }
    err = i2s_channel_enable(tx);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "speaker I2S enable failed: %s", esp_err_to_name(err));
        (void)i2s_del_channel(tx);
        k10_speaker_pins_low();
        return err;
    }

    s_speaker_i2s = tx;
    ESP_LOGI(TAG, "speaker amp held silent by I2S zero stream (%u bytes preloaded)",
             (unsigned int)preloaded);
    return ESP_OK;
}

/*
 * Run at the very start of app_main(), before MicroPython, USB, the LCD
 * backlight or the camera add load. This silences the speaker amplifier as
 * early as possible and records why the chip last reset so a boot loop can
 * be diagnosed from the serial log.
 */
void esp_vision_board_early_init(void)
{
    ESP_LOGI(TAG, "early init: reset reason=%d internal free=%u largest=%u psram free=%u",
             (int)esp_reset_reason(),
             (unsigned int)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
             (unsigned int)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
             (unsigned int)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
    (void)k10_speaker_silence();
}

esp_err_t esp_vision_k10_board_init(void)
{
    (void)k10_speaker_silence();
    return k10_expander_init();
}

esp_err_t esp_vision_k10_camera_reset(void)
{
    ESP_RETURN_ON_ERROR(esp_vision_k10_board_init(), TAG, "board init failed");

    uint8_t output = 0;
    ESP_RETURN_ON_ERROR(k10_expander_update(K10_CAMERA_RST, 0, &output),
                        TAG, "assert camera reset failed");
    vTaskDelay(pdMS_TO_TICKS(10));
    ESP_RETURN_ON_ERROR(k10_expander_update(0, K10_CAMERA_RST, &output),
                        TAG, "release camera reset failed");
    s_expander_output = output;
    vTaskDelay(pdMS_TO_TICKS(100));
    return ESP_OK;
}

void esp_vision_k10_backlight_set(bool on)
{
    if (esp_vision_k10_board_init() != ESP_OK) {
        return;
    }

    uint8_t output = 0;
    const esp_err_t ret = on
            ? k10_expander_update(0, K10_LCD_BL, &output)
            : k10_expander_update(K10_LCD_BL, 0, &output);
    if (ret == ESP_OK) {
        s_expander_output = output;
    } else {
        ESP_LOGW(TAG, "set backlight failed: %s", esp_err_to_name(ret));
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

static esp_err_t k10_panel_send_cmd(esp_lcd_panel_io_handle_t io, uint8_t cmd,
                                    const void *params, size_t param_len)
{
    return esp_lcd_panel_io_tx_param(io, cmd, params, param_len);
}

/*
 * Copy a window of pixels into panel GRAM.
 *
 * CASET/RASET open the address window once and a single RAMWR transfer sends
 * the complete pixel payload. esp_lcd_panel_io_tx_color splits that payload
 * into bus-sized (32 KiB) SPI transactions while holding CS asserted between
 * chunks, so the controller's internal address counter advances continuously
 * across the frame. Issuing a separate RAMWR per chunk would reset the
 * address pointer to the window origin on every chunk and overwrite the top
 * rows repeatedly while leaving the rest of the frame unwritten.
 *
 * The trailing command-less transaction drains every queued chunk and turns
 * any asynchronous SPI/DMA failure into a returned error.
 */
static esp_err_t k10_panel_write_color(esp_lcd_panel_io_handle_t io,
                                       const uint16_t *data, size_t total_bytes)
{
    esp_err_t ret = esp_lcd_panel_io_tx_color(io, ILI9341_CMD_RAMWR,
                                              (const void *)data, total_bytes);
    esp_err_t drain_ret = esp_lcd_panel_io_tx_param(io, -1, NULL, 0);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "RAMWR queue failed (%zu bytes): %s",
                 total_bytes, esp_err_to_name(ret));
        return ret;
    }
    if (drain_ret != ESP_OK) {
        ESP_LOGE(TAG, "RAMWR drain failed (%zu bytes): %s",
                 total_bytes, esp_err_to_name(drain_ret));
        return drain_ret;
    }
    return ESP_OK;
}

/* Robust board-local draw_bitmap replacement (error-checked full-window write). */
static esp_err_t k10_panel_draw_bitmap_robust(esp_lcd_panel_t *panel,
                                              int x_start, int y_start,
                                              int x_end, int y_end,
                                              const void *color_data)
{
    (void)panel;
    if (s_panel_io == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    if ((color_data == NULL) || (x_end <= x_start) || (y_end <= y_start)) {
        return ESP_ERR_INVALID_ARG;
    }

    const size_t total_bytes = (size_t)(x_end - x_start) *
                               (size_t)(y_end - y_start) * sizeof(uint16_t);

    /* 1. Column Address Set (CASET) */
    const uint8_t caset[4] = {
        (uint8_t)(x_start >> 8), (uint8_t)(x_start & 0xFF),
        (uint8_t)((x_end - 1) >> 8), (uint8_t)((x_end - 1) & 0xFF),
    };
    esp_err_t ret = k10_panel_send_cmd(s_panel_io, ILI9341_CMD_CASET, caset, sizeof(caset));
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "CASET failed: %s", esp_err_to_name(ret));
        return ret;
    }

    /* 2. Row Address Set (RASET) */
    const uint8_t raset[4] = {
        (uint8_t)(y_start >> 8), (uint8_t)(y_start & 0xFF),
        (uint8_t)((y_end - 1) >> 8), (uint8_t)((y_end - 1) & 0xFF),
    };
    ret = k10_panel_send_cmd(s_panel_io, ILI9341_CMD_RASET, raset, sizeof(raset));
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "RASET failed: %s", esp_err_to_name(ret));
        return ret;
    }

    /* 3. Single RAMWR stream covering the complete window */
    return k10_panel_write_color(s_panel_io, (const uint16_t *)color_data, total_bytes);
}

/*
 * Trampoline that swaps bytes around the robust draw path. The ILI9341
 * expects RGB565 MSB first while imlib keeps pixels in native little-endian
 * order. The draw path drains the SPI transfer before returning, so the
 * caller's framebuffer can be restored immediately afterwards.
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

typedef struct {
    uint8_t cmd;
    uint8_t len;
    uint8_t data[16];
    uint16_t delay_ms;
} k10_init_cmd_t;

static esp_err_t k10_panel_init_sequence(esp_lcd_panel_io_handle_t io)
{
    /* Vendor Ili9341_hw.config_hw() sequence for the K10 panel (240x320):
     * initial SLPOUT, the full power/VCOM/gamma table (including 0x37
     * vertical scroll start address and COLMOD 0x55), a second SLPOUT and
     * DISPON. apply_rotation() then writes MADCTL. */
    static const k10_init_cmd_t init_cmds[] = {
        {0xCF, 3, {0x00, 0xC1, 0x30}, 0},          /* Power Control B */
        {0xED, 4, {0x64, 0x03, 0x12, 0x81}, 0},    /* Power on Sequence Control */
        {0xE8, 3, {0x85, 0x00, 0x78}, 0},          /* Driver Timing Control A */
        {0xCB, 5, {0x39, 0x2C, 0x00, 0x34, 0x02}, 0}, /* Power Control A */
        {0xF7, 1, {0x20}, 0},                      /* Pump Ratio Control */
        {0xEA, 2, {0x00, 0x00}, 0},                /* Driver Timing Control B */
        {0xC0, 1, {0x23}, 0},                      /* Power Control 1 */
        {0xC1, 1, {0x10}, 0},                      /* Power Control 2 */
        {0xC5, 2, {0x3E, 0x28}, 0},                /* VCOM Control 1 */
        {0xC7, 1, {0x86}, 0},                      /* VCOM Control 2 */
        {0x37, 1, {0x00}, 0},                      /* Vertical Scrolling Start */
        {0x3A, 1, {0x55}, 0},                      /* COLMOD: 16-bit/pixel */
        {0xB1, 2, {0x00, 0x18}, 0},                /* Frame Rate Control */
        {0xB6, 3, {0x08, 0x82, 0x27}, 0},          /* Display Function Control */
        {0xF2, 1, {0x00}, 0},                      /* 3Gamma Function Disable */
        {0x26, 1, {0x01}, 0},                      /* Gamma Curve Select */
        /* Positive Gamma Correction */
        {0xE0, 15, {0x0F, 0x31, 0x2B, 0x0C, 0x0E, 0x08, 0x4E, 0xF1,
                    0x37, 0x07, 0x10, 0x03, 0x0E, 0x09, 0x00}, 0},
        /* Negative Gamma Correction */
        {0xE1, 15, {0x00, 0x0E, 0x14, 0x03, 0x11, 0x07, 0x31, 0xC1,
                    0x48, 0x08, 0x0F, 0x0C, 0x31, 0x36, 0x0F}, 0},
    };

    esp_err_t ret = k10_panel_send_cmd(io, ILI9341_CMD_SLPOUT, NULL, 0);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "SLPOUT failed: %s", esp_err_to_name(ret));
        return ret;
    }
    vTaskDelay(pdMS_TO_TICKS(100));

    for (size_t i = 0; i < sizeof(init_cmds) / sizeof(init_cmds[0]); i++) {
        ret = k10_panel_send_cmd(io, init_cmds[i].cmd, init_cmds[i].data, init_cmds[i].len);
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "Init cmd 0x%02X failed: %s", init_cmds[i].cmd, esp_err_to_name(ret));
            return ret;
        }
        if (init_cmds[i].delay_ms != 0) {
            vTaskDelay(pdMS_TO_TICKS(init_cmds[i].delay_ms));
        }
    }

    ret = k10_panel_send_cmd(io, ILI9341_CMD_SLPOUT, NULL, 0);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "SLPOUT (second) failed: %s", esp_err_to_name(ret));
        return ret;
    }
    vTaskDelay(pdMS_TO_TICKS(100));

    ret = k10_panel_send_cmd(io, ILI9341_CMD_DISPON, NULL, 0);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "DISPON failed: %s", esp_err_to_name(ret));
        return ret;
    }

    /* Vendor rot=2: BGR | MY = 0x88 (Ili9341_hw.apply_rotation(2)). */
    uint8_t madctl = 0;
    if (ESP_VISION_LCD_MIRROR_Y)  madctl |= ILI9341_MADCTL_MY;
    if (ESP_VISION_LCD_MIRROR_X)  madctl |= ILI9341_MADCTL_MX;
    if (ESP_VISION_LCD_SWAP_XY)   madctl |= ILI9341_MADCTL_MV;
    if (ESP_VISION_LCD_BGR_ORDER) madctl |= ILI9341_MADCTL_BGR;
    ret = k10_panel_send_cmd(io, ILI9341_CMD_MADCTL, &madctl, 1);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "MADCTL failed: %s", esp_err_to_name(ret));
        return ret;
    }
    ESP_LOGI(TAG, "vendor ILI9341 init done, MADCTL=0x%02X", madctl);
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
        /* The framebuffer lives in PSRAM; let the SPI DMA read it directly
         * instead of bouncing each 32 KiB chunk through internal RAM. */
        .flags.psram_dma_direct = true,
    };
    esp_lcd_panel_io_handle_t io = NULL;
    esp_err_t ret = esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)ESP_VISION_LCD_SPI_HOST,
                                             &io_config, &io);
    if (ret != ESP_OK) {
        goto fail;
    }

    /* Run the vendor init sequence directly on the panel IO. */
    ret = k10_panel_init_sequence(io);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Panel init sequence failed: %s", esp_err_to_name(ret));
        esp_lcd_panel_io_del(io);
        goto fail;
    }

    /* Create the IDF panel object only for the esp_lcd_panel_t handle
     * (draw_bitmap hook and DISPON/DISPOFF lifecycle). Do not call
     * esp_lcd_panel_init(): its generic power/VCOM/gamma table would
     * overwrite the vendor controller configuration programmed above. */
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
