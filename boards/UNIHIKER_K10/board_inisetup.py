# SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
#
# SPDX-License-Identifier: Apache-2.0

MAIN_PY = """\
import display
import image
import sensor
import sys
import time

# The GC2145 streams landscape QVGA (320x240) while the K10 panel is portrait
# (240x320). Rotating the preview by 90 degrees fills the panel; use 270 if the
# picture is upside down.
PREVIEW_ROTATION = 90

print("ESP-VISION UNIHIKER K10 ready")

try:
    lcd = display.Display(backlight=100)
except Exception as exc:
    print("Display init failed:", exc)
    sys.print_exception(exc)
    while True:
        time.sleep(1)

try:
    sensor.reset()
    sensor.set_pixformat(sensor.RGB565)
    sensor.set_framesize(sensor.QVGA)
    sensor.skip_frames(time=1000)
    print("Camera OK: %dx%d, live preview rotation=%d"
          % (sensor.width(), sensor.height(), PREVIEW_ROTATION))

    while True:
        img = sensor.snapshot()
        lcd.write(img, rotation=PREVIEW_ROTATION, fit=True)
        # Publish the frame for the host live preview. When no host is
        # subscribed this returns immediately without encoding a JPEG.
        img.flush()
except Exception as exc:
    print("Camera preview failed:", exc)
    canvas = image.Image(lcd.width(), lcd.height(), image.RGB565)
    canvas.draw_rectangle(0, 0, canvas.width(), canvas.height(),
                          color=(20, 0, 0), fill=True)
    canvas.draw_string(8, 8, "CAMERA ERROR", color=(255, 255, 255), scale=2)
    canvas.draw_string(8, 44, str(exc)[:38], color=(255, 96, 96), scale=1)
    lcd.write(canvas, fit=False)
    while True:
        time.sleep_ms(1000)
finally:
    sensor.shutdown()
    lcd.deinit()
"""

README_TXT = """\
ESP-VISION UNIHIKER K10

The default main.py starts a live camera preview. The GC2145 streams landscape
QVGA (320x240); the preview uses lcd.write(..., rotation=90) to fill the
portrait 240x320 ILI9341 panel. If the picture is upside down, change
PREVIEW_ROTATION to 270.

Expected board behavior:
- The LCD shows a full-screen upright camera image.
- RED must look red and BLUE must look blue; otherwise report the boardconfig
  colour-order or byte-swap setting.
- The USB CDC REPL prints "Camera OK: 320x240, live preview rotation=90".
- img.flush() publishes JPEG preview frames to the host when the ESP-VISION
  plugin or debug.capture_frame/capture_screen is connected.
- If camera initialization fails, the LCD shows "CAMERA ERROR" with the reason.

Tuning:
- PREVIEW_ROTATION accepts 0, 90, 180 or 270.
- sensor.set_hmirror()/set_vflip() can correct a mirrored image independently
  of the preview rotation.
"""
