# SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
#
# SPDX-License-Identifier: Apache-2.0

MAIN_PY = """\
import display
import image
import sensor
import time

COLORS = (
    ("WHITE", (255, 255, 255)),
    ("YELLOW", (255, 255, 0)),
    ("CYAN", (0, 255, 255)),
    ("GREEN", (0, 255, 0)),
    ("MAGENTA", (255, 0, 255)),
    ("RED", (255, 0, 0)),
    ("BLUE", (0, 0, 255)),
    ("BLACK", (0, 0, 0)),
)

print("ESP-VISION UNIHIKER_K10 ready")

lcd = display.Display(backlight=100)
frame = image.Image(lcd.width(), lcd.height(), image.RGB565)

try:
    width = frame.width()
    height = frame.height()
    bar_width = width // len(COLORS)

    for index, (_name, color) in enumerate(COLORS):
        x = index * bar_width
        w = width - x if index == len(COLORS) - 1 else bar_width
        frame.draw_rectangle(x, 0, w, height, color=color, fill=True)
    frame.draw_string(8, 8, "UNIHIKER K10", color=(0, 0, 0), scale=2)
    lcd.write(frame, fit=False)
    print("LCD color bars: %dx%d" % (width, height))

    # Camera smoke test: the GC2145 shares I2C0 with the LCD expander and is
    # reset through the expander, so this also validates SCCB coexistence.
    try:
        sensor.reset()
        sensor.set_pixformat(sensor.RGB565)
        sensor.set_framesize(sensor.QVGA)
        sensor.skip_frames(time=500)
        still = sensor.snapshot()
        print("Camera OK: %dx%d" % (still.width(), still.height()))
        sensor.shutdown()
    except Exception as exc:
        print("Camera failed:", exc)

    time.sleep_ms(3000)

    while True:
        for name, color in COLORS:
            frame.draw_rectangle(0, 0, width, height, color=color, fill=True)
            label = (0, 0, 0) if sum(color) > 382 else (255, 255, 255)
            frame.draw_string(8, 8, name, color=label, scale=2)
            lcd.write(frame, fit=False)
            print("LCD solid color:", name)
            time.sleep_ms(1000)
finally:
    lcd.deinit()
"""

README_TXT = """\
ESP-VISION UNIHIKER K10

The default main.py draws an LCD colour-bar chart, runs a camera capture
self-test and then cycles the eight primary colours. Use the ESP-VISION
VSCode extension or the USB CDC REPL to run scripts.

Expected board behavior:
- The 240x320 ILI9341 panel stays in portrait orientation.
- RED must look red and BLUE must look blue; otherwise report the boardconfig
  colour-order or byte-swap setting.
- The camera self-test prints "Camera OK: 320x240" on the USB CDC REPL. A
  captured frame is not drawn to the LCD yet.
- The backlight is switch-only (no PWM dimming) because it is driven by the
  PCA9555-compatible I/O expander at 0x20.
"""
