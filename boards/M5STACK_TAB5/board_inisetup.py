# SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
#
# SPDX-License-Identifier: Apache-2.0

MAIN_PY = """\
import display
import gc
import sensor
import time

print("ESP-VISION M5STACK_TAB5 ready (v0.4.5)")

lcd = None
frame_count = 0
started = time.ticks_us()

try:
    lcd = display.Display(1280, 720, backlight=100)
    sensor.reset()
    sensor.set_pixformat(sensor.RGB565)
    sensor.set_framesize(sensor.QVGA)
    sensor.skip_frames(time=1000)

    status = sensor.status()
    print("Camera PID: 0x%04x" % sensor.get_id())
    print("Raw: %dx%d, preview: %dx%d, LCD: %dx%d" %
          (status["raw_width"], status["raw_height"],
           sensor.width(), sensor.height(), lcd.width(), lcd.height()))

    while True:
        img = sensor.snapshot()
        lcd.write(img, roi=(0, 30, 320, 180), fit=True)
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
ESP-VISION M5Stack Tab5 v0.4.5

The default main.py previews the SC2356 camera on the ST7121/ST7123 LCD at
1280x720 landscape. It crops QVGA RGB565 frames to 16:9 before fitting, so the
preview fills the screen without distortion, and reports preview FPS and free
heap every 300 frames. Press Ctrl-C to stop; camera and LCD cleanup run in the
finally block. Touch, microSD and the ESP32-C6 remain outside this scope.
Edit main.py to run your Python vision script.
"""
