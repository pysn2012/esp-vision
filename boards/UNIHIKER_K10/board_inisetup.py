# SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
#
# SPDX-License-Identifier: Apache-2.0

MAIN_PY = """\
import display
import image
import sensor
import sys
import time

# The GC2145 outputs a native 240x320 portrait window on this board (see
# ESP_VISION_K10_CAMERA_PORTRAIT), so each frame fills the panel 1:1 without
# scaling and the sensor's default orientation is upright. If your unit shows
# the picture upside down use 180. With ESP_VISION_K10_CAMERA_PORTRAIT=0 the
# sensor streams landscape 320x240 instead: 0/180 then draw an upright
# letterboxed 240x180 strip, while 90/270 transpose the frame to fill the
# panel with the scene sideways.
PREVIEW_ROTATION = 0

print("ESP-VISION UNIHIKER K10 ready")

try:
    lcd = display.Display(backlight=100)
except Exception as exc:
    print("Display init failed:", exc)
    sys.print_exception(exc)
    while True:
        time.sleep(1)

# Boot status splash: makes bring-up state visible on the panel even when no
# serial console is attached. Remove once K10 bring-up settles.
try:
    import machine
    _reset_names = {
        machine.PWRON_RESET: "POWERON/BROWNOUT",
        machine.HARD_RESET: "HARD/PANIC",
        machine.WDT_RESET: "WDT",
        machine.DEEPSLEEP_RESET: "DEEPSLEEP",
        machine.SOFT_RESET: "SOFT",
    }
    _reset = _reset_names.get(machine.reset_cause(), str(machine.reset_cause()))
except Exception:
    _reset = "?"
try:
    splash = image.Image(lcd.width(), lcd.height(), image.RGB565)
    splash.draw_rectangle(0, 0, splash.width(), splash.height(),
                          color=(8, 16, 32), fill=True)
    splash.draw_string(12, 40, "ESP-VISION", color=(255, 255, 255), scale=2)
    splash.draw_string(12, 82, "UNIHIKER K10", color=(96, 200, 255), scale=1)
    splash.draw_string(12, 112, "display ok", color=(96, 255, 128), scale=2)
    splash.draw_string(12, 152, "reset: " + _reset, color=(255, 220, 96), scale=1)
    splash.draw_string(12, 182, "starting camera...", color=(200, 200, 200), scale=1)
    lcd.write(splash, fit=False)
    time.sleep_ms(1500)
except Exception as exc:
    print("Splash failed:", exc)
    sys.print_exception(exc)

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

The default main.py starts a live camera preview. On this board the GC2145
outputs a native 240x320 portrait window (a centred 3:4 crop of its array),
so lcd.write(..., rotation=0, fit=True) draws each frame 1:1 over the whole
240x320 ILI9341 panel with the scene upright. If the picture shows upside
down, change PREVIEW_ROTATION to 180.

Expected board behavior:
- The LCD shows a full-screen, upright camera image (the horizontal field of
  view is cropped to the panel's 3:4 shape).
- RED must look red and BLUE must look blue; otherwise report the boardconfig
  colour-order or byte-swap setting.
- The USB CDC REPL prints "Camera OK: 240x320, live preview rotation=0".
- Ctrl-C in the REPL stops the preview; Ctrl-D soft-resets and restarts it.
- img.flush() publishes JPEG preview frames to the host when the ESP-VISION
  plugin or debug.capture_frame/capture_screen is connected.
- The USB connection enumerates as a COM port (CDC) plus a removable FAT drive
  named ESP_FLASH (MSC). Copy .espdl/.tflite models to the drive root and load
  them as /flash/<name>, for example /flash/espdet_pico_224_224_face.espdl.
  The examples use /sdcard paths; change them to /flash on the K10.
- If camera initialization fails, the LCD shows "CAMERA ERROR" with the reason.

Tuning:
- sensor.set_framesize(sensor.QVGA) selects 240x320 and sensor.QQVGA selects
  120x160 on this board; sensor.width()/height() report the current size.
- PREVIEW_ROTATION accepts 0, 90, 180 or 270; 90/270 transpose the frame.
- sensor.set_hmirror()/set_vflip() can correct a mirrored image independently
  of the preview rotation.
"""
