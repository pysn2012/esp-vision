# SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
#
# SPDX-License-Identifier: Apache-2.0

MAIN_PY = """\
import display
import gc
import sensor
import time

print("ESP-VISION M5STACK_TAB5 ready (v0.4.13)")

# 0.0 keeps raw sensor colours (washed out), 1.0 is the full stock matrix.
CCM_STRENGTH = 0.5

lcd = None
frame_count = 0
started = time.ticks_us()

try:
    lcd = display.Display(1280, 720, backlight=100)
    sensor.reset()
    sensor.set_pixformat(sensor.RGB565)
    sensor.set_framesize(sensor.HD)
    sensor.skip_frames(time=1500)

    # Keep the colour matrix the IPA settled on: it is a calibrated
    # sensor-to-sRGB matrix whose rows sum to 1, so it leaves neutral colours
    # untouched. It is stored without white balance on this SoC.
    try:
        stock_ccm = sensor.get_isp("ccm")["matrix"]
    except Exception as exc:
        print("Stock CCM not read:", exc)
        stock_ccm = [1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 1.0]

    # Neutral lock for the SC2356 camera: the IPA controller's SC202CS-derived
    # colour-temperature model picks a wrong white-balance point (magenta cast)
    # and a wrong CCM table that cancels manual WB writes, rewriting both on
    # every stats tick (visible colour pulsing). Detach the controller after
    # the AE has settled, then apply the measured neutral gains so the WB is
    # what actually reaches the pixels.
    sensor.set_ipa(False)
    time.sleep_ms(500)
    # The stock matrix is calibrated for SC202CS, so use it at half strength:
    # identity leaves the raw sensor colours washed out (grey), full strength
    # risks a cast on this sensor. Raise CCM_STRENGTH toward 1.0 for more
    # saturated colours.
    ccm = [CCM_STRENGTH * v + (1.0 - CCM_STRENGTH) * e
           for v, e in zip(stock_ccm, [1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 1.0])]
    sensor.set_isp("ccm", enable=True, matrix=ccm)
    # Measured on a neutral target (whole-frame R/G and B/G within 3% of 1).
    # The earlier rg=2.0/bg=1.2 overshot red by ~50% and left a red cast.
    sensor.set_isp("wb", enable=True, rg=1.49, bg=1.52)
    # The stock LSC table is calibrated for SC202CS: it lifts the red plane to
    # 3.10x at the frame edges but green only to 2.24x, which tints the borders
    # pink. With LSC off the SC2356 R/G is flat across the frame, so it needs
    # shading correction for brightness only: copy the green table to all four
    # planes to keep vignetting compensation without the colour shift.
    try:
        lsc = dict(sensor.get_isp("lsc"))
        green = lsc["gain_gr"]
        lsc.update(enable=True, gain_r=green, gain_gb=green, gain_b=green)
        sensor.set_isp("lsc", **lsc)
    except Exception as exc:
        print("LSC luminance-only table not applied:", exc)
    # The denoiser keeps its low-light strength once the controller is gone
    # and softens the whole picture; switching it off measurably sharpens it.
    try:
        sensor.set_isp("bf", enable=False)
    except Exception as exc:
        print("Denoise not disabled:", exc)
    # The LCD sits behind the camera; mirror the preview so it reads naturally.
    sensor.set_hmirror(True)
    time.sleep_ms(300)

    status = sensor.status()
    print("Camera PID: 0x%04x" % sensor.get_id())
    print("Raw: %dx%d, preview: %dx%d, LCD: %dx%d" %
          (status["raw_width"], status["raw_height"],
           sensor.width(), sensor.height(), lcd.width(), lcd.height()))

    while True:
        img = sensor.snapshot()
        lcd.write(img)
        frame_count += 1
        if frame_count >= 300:
            elapsed_us = time.ticks_diff(time.ticks_us(), started)
            gc.collect()
            print("Preview: %.2f FPS, free heap: %d bytes" %
                  (frame_count * 1000000.0 / elapsed_us, gc.mem_free()))
            frame_count = 0
            started = time.ticks_us()
finally:
    try:
        sensor.shutdown()
    except Exception as exc:
        print("Camera shutdown:", exc)
    if lcd is not None:
        try:
            lcd.deinit()
        except Exception as exc:
            print("LCD shutdown:", exc)
"""

README_TXT = """\
ESP-VISION M5Stack Tab5 v0.4.13

The default main.py previews the SC2356 camera on the ST7121/ST7123 LCD at
native 1280x720, mirrored left-right. After the auto exposure settles, the
IPA controller is detached and a measured neutral white balance (rg=1.49,
bg=1.52) is applied with the stock colour matrix at CCM_STRENGTH (0.5): the
stock SC202CS tuning drives this sensor to a magenta cast and rewrites manual
ISP writes every stats tick. LSC keeps the stock green table on all four
planes, which corrects vignetting without the pink borders the stock red
table causes, and the denoiser is off for sharpness. The gains are fixed for
indoor lighting; retune them under a different illuminant. Press Ctrl-C to
stop; camera and LCD cleanup run in the finally
block. Touch, microSD and the ESP32-C6 remain outside this scope. Edit
main.py to run your Python vision script.
"""
