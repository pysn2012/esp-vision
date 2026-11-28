# SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
#
# SPDX-License-Identifier: Apache-2.0

MAIN_PY = """\
import gc
import sensor
import time

print("ESP-VISION M5STACK_TAB5 ready (v0.3)")

try:
    sensor.reset()
    sensor.set_pixformat(sensor.RGB565)
    sensor.set_framesize(sensor.QVGA)
    sensor.skip_frames(time=1000)

    status = sensor.status()
    print("Camera PID: 0x%04x" % sensor.get_id())
    print("Raw: %dx%d, output: %dx%d" %
          (status["raw_width"], status["raw_height"], sensor.width(), sensor.height()))

    frame_count = 100
    started = time.ticks_us()
    for index in range(frame_count):
        img = sensor.snapshot()
        if (index + 1) % 25 == 0:
            gc.collect()
            print("Captured %d/%d frames (%d bytes)" %
                  (index + 1, frame_count, img.size()))
    elapsed_us = time.ticks_diff(time.ticks_us(), started)
    print("Capture complete: %.2f FPS, free heap: %d bytes" %
          (frame_count * 1000000.0 / elapsed_us, gc.mem_free()))
finally:
    try:
        sensor.shutdown()
    except OSError:
        pass
"""

README_TXT = """\
ESP-VISION M5Stack Tab5 v0.3

This build initializes the SC2356 camera through the SC202CS-compatible CSI
driver and runs a 100-frame RGB565 capture self-test at QVGA. The ST7121/ST7123
LCD driver is included; the default script does not start live preview yet.
Edit main.py to run your Python vision script.
"""
