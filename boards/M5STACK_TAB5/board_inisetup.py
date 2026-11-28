# SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
#
# SPDX-License-Identifier: Apache-2.0

MAIN_PY = """\
import display
import image
import time

print("ESP-VISION M5STACK_TAB5 ready (v0.2)")

COLORS = (
    (255, 0, 0),
    (0, 255, 0),
    (0, 0, 255),
    (255, 255, 255),
    (0, 0, 0),
)

lcd = display.Display(1280, 720, backlight=100)
frame = image.Image(lcd.width(), lcd.height(), image.RGB565)

try:
    width = frame.width()
    height = frame.height()
    bar_width = width // len(COLORS)
    for index, color in enumerate(COLORS):
        x = index * bar_width
        w = width - x if index == len(COLORS) - 1 else bar_width
        frame.draw_rectangle(x, 0, w, height, color=color, fill=True)
    frame.draw_string(12, 12, "TAB5 1280x720", color=(255, 255, 255), scale=2)
    lcd.write(frame, fit=False)
    print("LCD size: %dx%d" % (width, height))

    while True:
        for color in COLORS:
            frame.draw_rectangle(0, 0, width, height, color=color, fill=True)
            frame.draw_string(12, 12, "TAB5 LCD TEST", color=(255, 255, 255), scale=2)
            lcd.write(frame, fit=False)
            time.sleep_ms(1000)
finally:
    lcd.deinit()
"""

README_TXT = """\
ESP-VISION M5Stack Tab5 v0.2

This build initializes the ST7121/ST7123 MIPI-DSI LCD and runs an LCD self-test.
The logical display is 1280x720 landscape. Camera support is not enabled yet.
Edit main.py to run your Python vision script.
"""
