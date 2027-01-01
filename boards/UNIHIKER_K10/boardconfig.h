/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef ESP_VISION_BOARD_CONFIG_H
#define ESP_VISION_BOARD_CONFIG_H

#define ESP_VISION_BOARD_ARCH                  "ESP32S3"
#define ESP_VISION_BOARD_TYPE                  "UNIHIKER_K10"
#define ESP_VISION_PORT_ESP32                       (1)

#define ESP_VISION_IMLIB_PROFILER_ENABLE            (0)
#define ESP_VISION_IMLIB_GPU_ENABLE                 (0)
#define ESP_VISION_IMLIB_JPEG_CODEC_ENABLE          (0)

#define ESP_VISION_CACHE_LINE_SIZE                  (32)
#define ESP_VISION_ALLOC_ALIGNMENT                  (ESP_VISION_CACHE_LINE_SIZE)
#define ESP_VISION_DMA_ALIGNMENT                    (ESP_VISION_CACHE_LINE_SIZE)

#define ESP_VISION_JPEG_QUALITY_LOW                 (60)
#define ESP_VISION_JPEG_QUALITY_HIGH                (60)
#define ESP_VISION_JPEG_QUALITY_THRESHOLD           (320 * 240 * 2)

/* Camera configuration.
 *
 * The GC2145 is connected through DVP. Its PWDN pin is not wired and its
 * RESET pin is driven by the board I/O expander, not by a GPIO. SCCB shares
 * the board I2C0 bus with the expander: -1 tells esp32-camera to reuse the
 * already installed port selected by ESP_VISION_CAMERA_SCCB_I2C_PORT.
 */
#define ESP_VISION_CAMERA_SENSOR_ID                 (0x2145)

/* Frame layout.
 *
 * The K10 panel is portrait (240x320) and the GC2145 is mounted with its
 * long side across the panel width, so the stock landscape QVGA frame
 * (320x240) can only be letterboxed or shown sideways. With
 * ESP_VISION_K10_CAMERA_PORTRAIT the sensor crops a 3:4 window of its array
 * and outputs it natively: QVGA becomes 240x320 and QQVGA 120x160, matching
 * the panel 1:1 like the vendor K10 firmware. The pixel count equals the
 * landscape sizes, so the esp32-camera DMA buffers stay unchanged; only the
 * GC2145 window registers differ (see k10_gc2145_set_window()).
 * Set to 0 for the stock landscape 320x240 / 160x120 frames. */
#define ESP_VISION_K10_CAMERA_PORTRAIT              (1)
#if ESP_VISION_K10_CAMERA_PORTRAIT
#define ESP_VISION_CAMERA_OUTPUT_QQVGA_WIDTH        (120)
#define ESP_VISION_CAMERA_OUTPUT_QQVGA_HEIGHT       (160)
#define ESP_VISION_CAMERA_OUTPUT_QVGA_WIDTH         (240)
#define ESP_VISION_CAMERA_OUTPUT_QVGA_HEIGHT        (320)
#else
#define ESP_VISION_CAMERA_OUTPUT_QQVGA_WIDTH        (160)
#define ESP_VISION_CAMERA_OUTPUT_QQVGA_HEIGHT       (120)
#define ESP_VISION_CAMERA_OUTPUT_QVGA_WIDTH         (320)
#define ESP_VISION_CAMERA_OUTPUT_QVGA_HEIGHT        (240)
#endif
/* Landscape sizes esp32-camera allocates and reports for these framesizes. */
#define ESP_VISION_CAMERA_DRIVER_QQVGA_WIDTH        (160)
#define ESP_VISION_CAMERA_DRIVER_QQVGA_HEIGHT       (120)
#define ESP_VISION_CAMERA_DRIVER_QVGA_WIDTH         (320)
#define ESP_VISION_CAMERA_DRIVER_QVGA_HEIGHT        (240)
#define ESP_VISION_CAMERA_RAW_INPUT_WIDTH           (ESP_VISION_CAMERA_OUTPUT_QVGA_WIDTH)
#define ESP_VISION_CAMERA_RAW_INPUT_HEIGHT          (ESP_VISION_CAMERA_OUTPUT_QVGA_HEIGHT)
#define ESP_VISION_CAMERA_ACTIVE_INPUT_WIDTH        (ESP_VISION_CAMERA_OUTPUT_QVGA_WIDTH)
#define ESP_VISION_CAMERA_ACTIVE_INPUT_HEIGHT       (ESP_VISION_CAMERA_OUTPUT_QVGA_HEIGHT)
#define ESP_VISION_CAMERA_BUFFER_COUNT              (2)
#define ESP_VISION_CAMERA_SCCB_I2C_PORT             (0)
#define ESP_VISION_CAMERA_SCCB_I2C_SCL_PIN          (-1)
#define ESP_VISION_CAMERA_SCCB_I2C_SDA_PIN          (-1)
#define ESP_VISION_CAMERA_SENSOR_RESET_PIN          (-1)
#define ESP_VISION_CAMERA_SENSOR_PWDN_PIN           (-1)
#define ESP_VISION_CAMERA_SCCB_I2C_FREQ             (100000)
#define ESP_VISION_CAMERA_XCLK_PIN                  (7)
/* The vendor K10 camera module uses the GC2145. The official DFRobot
 * MicroPython port empirically abandoned 10 MHz for 15 MHz (its source
 * keeps a commented-out 10000000 line); at 10 MHz the sensor PLL does not
 * lock and esp_camera_fb_get() times out although the SCCB probe still
 * succeeds. 15 MHz matches that port; 20 MHz is also known good. */
#define ESP_VISION_CAMERA_XCLK_FREQ                 (15000000)
#define ESP_VISION_CAMERA_XCLK_LEDC_TIMER           (1)
#define ESP_VISION_CAMERA_XCLK_LEDC_CHANNEL         (2)
#define ESP_VISION_CAMERA_DVP_PCLK_PIN              (17)
#define ESP_VISION_CAMERA_DVP_VSYNC_PIN             (4)
#define ESP_VISION_CAMERA_DVP_HSYNC_PIN             (5)
#define ESP_VISION_CAMERA_DVP_D0_PIN                (8)
#define ESP_VISION_CAMERA_DVP_D1_PIN                (10)
#define ESP_VISION_CAMERA_DVP_D2_PIN                (11)
#define ESP_VISION_CAMERA_DVP_D3_PIN                (9)
#define ESP_VISION_CAMERA_DVP_D4_PIN                (18)
#define ESP_VISION_CAMERA_DVP_D5_PIN                (16)
#define ESP_VISION_CAMERA_DVP_D6_PIN                (15)
#define ESP_VISION_CAMERA_DVP_D7_PIN                (6)

/* GC2145 DVP output is big-endian RGB565 by default; imlib expects the
 * native little-endian representation. Flip this switch if bring-up shows
 * swapped colours. */
#define ESP_VISION_K10_CAMERA_SWAP_RGB565           (1)

/* Board I2C0 and XL9535/PCA9555-compatible I/O expander. */
#define ESP_VISION_K10_I2C_PORT                     (0)
#define ESP_VISION_K10_I2C_SCL_PIN                  (48)
#define ESP_VISION_K10_I2C_SDA_PIN                  (47)
#define ESP_VISION_K10_I2C_FREQ                     (100000)
#define ESP_VISION_K10_EXPANDER_ADDR                (0x20)
/* Expander register 0x02 output bits. */
#define ESP_VISION_K10_EXPANDER_LCD_BL              (1 << 0)
#define ESP_VISION_K10_EXPANDER_CAMERA_RST          (1 << 1)

/* Vendor speaker I2S1 pins. ESP-VISION keeps these fed with valid I2S zero
 * samples (see k10_speaker_silence()) so the always-enabled NS4168 amplifier
 * stays muted instead of amplifying floating-pin noise. */
#define ESP_VISION_K10_SPEAKER_SCK_PIN              (0)
#define ESP_VISION_K10_SPEAKER_WS_PIN               (38)
#define ESP_VISION_K10_SPEAKER_SD_PIN               (45)

/* LCD configuration: ILI9341 240x320 portrait on SPI2. */
#define ESP_VISION_LCD_WIDTH                        (240)
#define ESP_VISION_LCD_HEIGHT                       (320)
#define ESP_VISION_LCD_SPI_HOST                     (SPI2_HOST)
#define ESP_VISION_LCD_PIXEL_CLOCK_HZ               (40 * 1000 * 1000)
#define ESP_VISION_LCD_CMD_BITS                     (8)
#define ESP_VISION_LCD_PARAM_BITS                   (8)
#define ESP_VISION_LCD_BPP                          (16)
#define ESP_VISION_LCD_PIN_MOSI                     (21)
#define ESP_VISION_LCD_PIN_CLK                      (12)
#define ESP_VISION_LCD_PIN_CS                       (14)
#define ESP_VISION_LCD_PIN_DC                       (13)
#define ESP_VISION_LCD_PIN_RST                      (-1)
#define ESP_VISION_LCD_SPI_MODE                     (0)
#define ESP_VISION_LCD_TRANS_QUEUE_DEPTH            (10)

/* Panel orientation and colour tuning.
 *
 * The K10 vendor firmware applies rotation 2 through
 * Ili9341_hw.apply_rotation(2) (ili9xxx.py), which writes MADCTL
 * _MADCTL_BGR | _MADCTL_ROTS[2] = BGR | MY = 0x88: row order is inverted,
 * column order is not, and red/blue are swapped.
 * Do not add MX here; 0xC8 would mirror the panel horizontally. */
#define ESP_VISION_LCD_MIRROR_X                     (0)
#define ESP_VISION_LCD_MIRROR_Y                     (1)
#define ESP_VISION_LCD_SWAP_XY                      (0)
#define ESP_VISION_LCD_INVERT_COLOR                 (0)
#define ESP_VISION_LCD_BGR_ORDER                    (1)

/* ILI9341 expects RGB565 MSB first; imlib stores native little-endian. */
#define ESP_VISION_LCD_SWAP_BYTES                   (1)

/* Keep the 153600-byte portrait framebuffer in PSRAM so the internal DMA
 * heap stays available to the GC2145 DVP camera driver. The K10 panel IO
 * sets psram_dma_direct so SPI DMA reads the PSRAM buffer without bounce
 * copies; internal DMA RAM remains the fallback if PSRAM is unavailable. */
#define ESP_VISION_LCD_FRAMEBUFFER_IN_PSRAM         (1)

/* SD card configuration (SPI3, shared with the font chip). */
#define ESP_VISION_SDCARD_MOUNT_PATH                "/sdcard"
#define ESP_VISION_SDCARD_SLOT                      (0)
#define ESP_VISION_SDCARD_BUS_WIDTH                 (1)
#define ESP_VISION_SDCARD_CLK_PIN                   (44)
#define ESP_VISION_SDCARD_CMD_PIN                   (42)
#define ESP_VISION_SDCARD_D0_PIN                    (41)
#define ESP_VISION_SDCARD_CS_PIN                    (40)

/* Host transport. Wi-Fi/TCP is deferred for the first K10 bring-up. */
#define ESP_VISION_ENABLE_BACKGROUND_NETWORK       (0)
#define ESP_VISION_WIFI_DEFAULT_SSID                ""
#define ESP_VISION_WIFI_DEFAULT_PASSWORD            ""
#define ESP_VISION_TRANSPORT_DEFAULT_SINK          "usb"
#define ESP_VISION_TRANSPORT_FALLBACK_SINK         "usb"
#define ESP_VISION_ENABLE_TCP_TRANSPORT            (0)
#define ESP_VISION_TCP_PORT                        (3232)

#endif /* ESP_VISION_BOARD_CONFIG_H */
