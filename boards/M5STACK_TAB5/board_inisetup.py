# SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
#
# SPDX-License-Identifier: Apache-2.0

MAIN_PY = """\
import display
import gc
import sensor
import time

print("ESP-VISION M5STACK_TAB5 ready (v0.4.11)")

lcd = None
frame_count = 0
started = time.ticks_us()

try:
    lcd = display.Display(1280, 720, backlight=100)
    sensor.reset()
    sensor.set_pixformat(sensor.RGB565)
    sensor.set_framesize(sensor.HD)
    sensor.skip_frames(time=1500)

    # Neutral lock for the SC2356 camera: the IPA controller's SC202CS-derived
    # colour-temperature model picks a wrong white-balance point (magenta cast)
    # and a wrong CCM table that cancels manual WB writes, rewriting both on
    # every stats tick (visible colour pulsing). Detach the controller after
    # the AE has settled, then apply the measured neutral gains with an
    # identity CCM so the WB is what actually reaches the pixels. LSC stays
    # enabled with the SC202CS calibration: it is mismatched for this lens
    # but removing it costs more (grey, soft image) than the residual edge
    # tint it leaves behind.
    sensor.set_ipa(False)
    time.sleep_ms(500)
    sensor.set_isp("ccm", enable=True, matrix=[1.0, 0.0, 0.0,
                                               0.0, 1.0, 0.0,
                                               0.0, 0.0, 1.0])
    sensor.set_isp("wb", enable=True, rg=2.0, bg=1.2)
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
ESP-VISION M5Stack Tab5 v0.4.11

The default main.py previews the SC2356 camera on the ST7121/ST7123 LCD at
native 1280x720. After the auto exposure settles, the IPA controller is
detached and a measured neutral white balance (rg=2.0, bg=1.2) is applied
with an identity CCM: the stock SC202CS tuning drives this sensor to a
magenta cast and rewrites manual ISP writes every stats tick. LSC keeps the
stock calibration; a proper SC2356 lens-shading recalibration is future
work. Press Ctrl-C to stop; camera and LCD cleanup run in the finally
block. Touch, microSD and the ESP32-C6 remain outside this scope. Edit
main.py to run your Python vision script.
"""
