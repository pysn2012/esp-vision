/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "esp_cache.h"
#include "esp_err.h"
#include "esp_io_expander.h"
#include "esp_io_expander_pi4ioe5v6408.h"
#include "esp_lcd_panel_interface.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_st7123.h"
#include "esp_log.h"
#include "driver/i2c_master.h"
#include "driver/ppa.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "boardconfig.h"
#include "dev_display_lcd.h"
#include "esp_board_manager.h"
#include "esp_board_manager_defs.h"
#include "esp_board_manager_includes.h"
#include "lcd_init_st7121.h"
#include "lcd_init_st7123.h"

#define TAB5_LCD_RESET_PIN       (4)
#define TAB5_TOUCH_ENABLE_PIN    (5)
#define TAB5_CAMERA_ENABLE_PIN   (6)
#define TAB5_TOUCH_I2C_ADDR      (0x55)
#define TAB5_TOUCH_FW_REG        (0x0000)
#define TAB5_DSI_LANE_MBPS       (965)

static const char *TAG = "tab5_lcd";

static ppa_client_handle_t s_ppa_client;
static void *s_panel_fb;
static size_t s_panel_fb_size;
static const char *s_panel_name;
static esp_err_t (*s_original_draw_bitmap)(esp_lcd_panel_t *, int, int, int, int, const void *);
static esp_err_t (*s_original_del)(esp_lcd_panel_t *);

esp_err_t io_expander_factory_entry_t(i2c_master_bus_handle_t i2c_bus,
                                      const uint16_t dev_addr,
                                      esp_io_expander_handle_t *handle_ret)
{
    return esp_io_expander_new_i2c_pi4ioe5v6408(i2c_bus, dev_addr, handle_ret);
}

static esp_err_t tab5_lcd_reset(esp_io_expander_handle_t expander)
{
    esp_err_t ret = esp_io_expander_set_output_mode(expander, 1U << TAB5_LCD_RESET_PIN,
                                                    IO_EXPANDER_OUTPUT_MODE_PUSH_PULL);
    if (ret != ESP_OK) {
        return ret;
    }
    ret = esp_io_expander_set_dir(expander, 1U << TAB5_LCD_RESET_PIN, IO_EXPANDER_OUTPUT);
    if (ret != ESP_OK) {
        return ret;
    }
    ret = esp_io_expander_set_level(expander, 1U << TAB5_LCD_RESET_PIN, 0);
    if (ret != ESP_OK) {
        return ret;
    }
    vTaskDelay(pdMS_TO_TICKS(10));

    ret = esp_io_expander_set_pullupdown(expander, 1U << TAB5_LCD_RESET_PIN, IO_EXPANDER_PULL_UP);
    if (ret != ESP_OK) {
        return ret;
    }
    ret = esp_io_expander_set_dir(expander, 1U << TAB5_LCD_RESET_PIN, IO_EXPANDER_INPUT);
    if (ret != ESP_OK) {
        return ret;
    }
    ret = esp_io_expander_set_output_mode(expander, 1U << TAB5_LCD_RESET_PIN,
                                          IO_EXPANDER_OUTPUT_MODE_OPEN_DRAIN);
    if (ret != ESP_OK) {
        return ret;
    }
    vTaskDelay(pdMS_TO_TICKS(50));
    return ESP_OK;
}

static esp_err_t tab5_lcd_detect_panel(i2c_master_bus_handle_t i2c_bus, bool *is_st7121)
{
    if (i2c_master_probe(i2c_bus, TAB5_TOUCH_I2C_ADDR, 100) != ESP_OK) {
        ESP_LOGE(TAG, "No ST712x touch controller found; unsupported Tab5 LCD revision");
        return ESP_ERR_NOT_FOUND;
    }

    i2c_device_config_t device_config = {
        .device_address = TAB5_TOUCH_I2C_ADDR,
        .scl_speed_hz = 400000,
    };
    i2c_master_dev_handle_t device = NULL;
    esp_err_t ret = i2c_master_bus_add_device(i2c_bus, &device_config, &device);
    if (ret != ESP_OK) {
        return ret;
    }

    const uint8_t register_address[] = {TAB5_TOUCH_FW_REG >> 8, TAB5_TOUCH_FW_REG & 0xff};
    uint8_t firmware_version = 0;
    ret = i2c_master_transmit_receive(device, register_address, sizeof(register_address),
                                      &firmware_version, sizeof(firmware_version), 100);
    (void)i2c_master_bus_rm_device(device);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to read ST712x firmware version: %s", esp_err_to_name(ret));
        return ret;
    }

    if (firmware_version == 1) {
        *is_st7121 = true;
        s_panel_name = "ST7121";
    } else if (firmware_version == 3) {
        *is_st7121 = false;
        s_panel_name = "ST7123";
    } else {
        ESP_LOGE(TAG, "Unsupported ST712x firmware version: %u", firmware_version);
        return ESP_ERR_NOT_SUPPORTED;
    }
    ESP_LOGI(TAG, "Detected Tab5 LCD: %s (touch firmware %u)", s_panel_name, firmware_version);
    return ESP_OK;
}

static esp_err_t tab5_lcd_draw_bitmap(esp_lcd_panel_t *panel,
                                      int x_start,
                                      int y_start,
                                      int x_end,
                                      int y_end,
                                      const void *color_data)
{
    if ((s_ppa_client == NULL) || (s_panel_fb == NULL) || (s_original_draw_bitmap == NULL)) {
        return ESP_ERR_INVALID_STATE;
    }
    if ((color_data == NULL) || (x_start < 0) || (y_start < 0) ||
            (x_end > ESP_VISION_LCD_WIDTH) || (y_end > ESP_VISION_LCD_HEIGHT) ||
            (x_end <= x_start) || (y_end <= y_start)) {
        return ESP_ERR_INVALID_ARG;
    }

    size_t input_size = (size_t)(x_end - x_start) * (y_end - y_start) * sizeof(uint16_t);
    esp_err_t ret = esp_cache_msync((void *)color_data, input_size,
                                    ESP_CACHE_MSYNC_FLAG_DIR_C2M |
                                    ESP_CACHE_MSYNC_FLAG_UNALIGNED);
    if (ret != ESP_OK) {
        return ret;
    }
    ret = esp_cache_msync(s_panel_fb, s_panel_fb_size,
                          ESP_CACHE_MSYNC_FLAG_DIR_C2M |
                          ESP_CACHE_MSYNC_FLAG_INVALIDATE);
    if (ret != ESP_OK) {
        return ret;
    }

    ppa_srm_oper_config_t operation = {
        .in = {
            .buffer = color_data,
            .pic_w = ESP_VISION_LCD_WIDTH,
            .pic_h = ESP_VISION_LCD_HEIGHT,
            .block_w = x_end - x_start,
            .block_h = y_end - y_start,
            .block_offset_x = x_start,
            .block_offset_y = y_start,
            .srm_cm = PPA_SRM_COLOR_MODE_RGB565,
        },
        .out = {
            .buffer = s_panel_fb,
            .buffer_size = s_panel_fb_size,
            .pic_w = ESP_VISION_LCD_PHYSICAL_WIDTH,
            .pic_h = ESP_VISION_LCD_PHYSICAL_HEIGHT,
            .block_offset_x = ESP_VISION_LCD_PHYSICAL_WIDTH - y_end,
            .block_offset_y = x_start,
            .srm_cm = PPA_SRM_COLOR_MODE_RGB565,
        },
        .rotation_angle = PPA_SRM_ROTATION_ANGLE_270,
        .scale_x = 1.0f,
        .scale_y = 1.0f,
        .mode = PPA_TRANS_MODE_BLOCKING,
    };
    ret = ppa_do_scale_rotate_mirror(s_ppa_client, &operation);
    if (ret != ESP_OK) {
        return ret;
    }
    ret = esp_cache_msync(s_panel_fb, s_panel_fb_size, ESP_CACHE_MSYNC_FLAG_DIR_M2C);
    if (ret != ESP_OK) {
        return ret;
    }

    return s_original_draw_bitmap(panel, 0, 0,
                                  ESP_VISION_LCD_PHYSICAL_WIDTH,
                                  ESP_VISION_LCD_PHYSICAL_HEIGHT,
                                  s_panel_fb);
}

static esp_err_t tab5_lcd_panel_del(esp_lcd_panel_t *panel)
{
    esp_err_t (*original_del)(esp_lcd_panel_t *) = s_original_del;
    if (s_ppa_client != NULL) {
        (void)ppa_unregister_client(s_ppa_client);
        s_ppa_client = NULL;
    }
    s_panel_fb = NULL;
    s_panel_fb_size = 0;
    s_original_draw_bitmap = NULL;
    s_original_del = NULL;
    return original_del(panel);
}

esp_err_t lcd_dsi_panel_factory_entry_t(esp_lcd_dsi_bus_handle_t dsi_handle,
                                        dev_display_lcd_config_t *lcd_cfg,
                                        dev_display_lcd_handles_t *lcd_handles)
{
    esp_io_expander_handle_t *expander_handle = NULL;
    esp_err_t ret = esp_board_manager_get_device_handle(ESP_BOARD_DEVICE_NAME_GPIO_EXPANDER,
                                                        (void **)&expander_handle);
    if ((ret != ESP_OK) || (expander_handle == NULL) || (*expander_handle == NULL)) {
        return ESP_ERR_INVALID_STATE;
    }
    esp_io_expander_handle_t expander = *expander_handle;

    ret = tab5_lcd_reset(expander);
    if (ret != ESP_OK) {
        return ret;
    }
    ret = esp_io_expander_set_output_mode(expander, 1U << TAB5_TOUCH_ENABLE_PIN,
                                          IO_EXPANDER_OUTPUT_MODE_PUSH_PULL);
    if (ret != ESP_OK) {
        return ret;
    }
    ret = esp_io_expander_set_dir(expander, 1U << TAB5_TOUCH_ENABLE_PIN, IO_EXPANDER_OUTPUT);
    if (ret != ESP_OK) {
        return ret;
    }
    ret = esp_io_expander_set_level(expander, 1U << TAB5_TOUCH_ENABLE_PIN, 1);
    if (ret != ESP_OK) {
        return ret;
    }
    vTaskDelay(pdMS_TO_TICKS(500));

    i2c_master_bus_handle_t i2c_bus = NULL;
    ret = esp_board_periph_ref_handle(ESP_BOARD_PERIPH_NAME_I2C_MASTER, (void **)&i2c_bus);
    if (ret != ESP_OK) {
        return ret;
    }
    bool is_st7121 = false;
    ret = tab5_lcd_detect_panel(i2c_bus, &is_st7121);
    (void)esp_board_periph_unref_handle(ESP_BOARD_PERIPH_NAME_I2C_MASTER);
    if (ret != ESP_OK) {
        return ret;
    }
    ret = esp_io_expander_set_level(expander, 1U << TAB5_TOUCH_ENABLE_PIN, 0);
    if (ret != ESP_OK) {
        return ret;
    }

    esp_lcd_dpi_panel_config_t dpi_config = lcd_cfg->sub_cfg.dsi.dpi_config;
    if (is_st7121) {
        dpi_config.video_timing.vsync_back_porch = 24;
        dpi_config.video_timing.vsync_pulse_width = 20;
        dpi_config.video_timing.vsync_front_porch = 200;
    }

    st7123_vendor_config_t vendor_config = {
        .init_cmds = is_st7121 ? disp_init_data_st7121 : disp_init_data_st7123,
        .init_cmds_size = is_st7121 ?
                          sizeof(disp_init_data_st7121) / sizeof(disp_init_data_st7121[0]) :
                          sizeof(disp_init_data_st7123) / sizeof(disp_init_data_st7123[0]),
        .mipi_config = {
            .dsi_bus = dsi_handle,
            .dpi_config = &dpi_config,
        },
    };
    esp_lcd_panel_dev_config_t panel_config = {
        .reset_gpio_num = -1,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
        .data_endian = LCD_RGB_DATA_ENDIAN_LITTLE,
        .bits_per_pixel = 16,
        .flags.reset_active_high = 0,
        .vendor_config = &vendor_config,
    };
    esp_lcd_panel_handle_t panel = NULL;
    ret = esp_lcd_new_panel_st7123(lcd_handles->io_handle, &panel_config, &panel);
    if (ret != ESP_OK) {
        return ret;
    }

    void *frame_buffer = NULL;
    ret = esp_lcd_dpi_panel_get_frame_buffer(panel, 1, &frame_buffer);
    if (ret != ESP_OK) {
        goto fail_panel;
    }
    ppa_client_config_t ppa_config = {
        .oper_type = PPA_OPERATION_SRM,
        .max_pending_trans_num = 1,
        .data_burst_length = PPA_DATA_BURST_LENGTH_128,
    };
    ret = ppa_register_client(&ppa_config, &s_ppa_client);
    if (ret != ESP_OK) {
        goto fail_panel;
    }

    s_panel_fb = frame_buffer;
    s_panel_fb_size = (size_t)ESP_VISION_LCD_PHYSICAL_WIDTH *
                      ESP_VISION_LCD_PHYSICAL_HEIGHT * sizeof(uint16_t);
    s_original_draw_bitmap = panel->draw_bitmap;
    s_original_del = panel->del;
    panel->draw_bitmap = tab5_lcd_draw_bitmap;
    panel->del = tab5_lcd_panel_del;
    lcd_handles->panel_handle = panel;
    lcd_cfg->lcd_width = ESP_VISION_LCD_PHYSICAL_WIDTH;
    lcd_cfg->lcd_height = ESP_VISION_LCD_PHYSICAL_HEIGHT;
    ESP_LOGI(TAG, "Installed %s landscape wrapper: %dx%d -> %dx%d, DSI %d Mbps",
             s_panel_name, ESP_VISION_LCD_WIDTH, ESP_VISION_LCD_HEIGHT,
             ESP_VISION_LCD_PHYSICAL_WIDTH, ESP_VISION_LCD_PHYSICAL_HEIGHT,
             TAB5_DSI_LANE_MBPS);
    return ESP_OK;

fail_panel:
    (void)esp_lcd_panel_del(panel);
    return ret;
}
