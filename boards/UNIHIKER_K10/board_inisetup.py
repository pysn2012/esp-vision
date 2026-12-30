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
# (240x320). Rotating the preview by 270 degrees (90 degrees counter-clockwise)
# fills the panel upright; use 90 if the picture is upside down.
PREVIEW_ROTATION = 270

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

The default main.py starts a live camera preview. The GC2145 streams landscape
QVGA (320x240); the preview uses lcd.write(..., rotation=270) (90 degrees
counter-clockwise) to fill the portrait 240x320 ILI9341 panel upright. If the
picture is upside down, change PREVIEW_ROTATION to 90.

Expected board behavior:
- The LCD shows a full-screen upright camera image.
- RED must look red and BLUE must look blue; otherwise report the boardconfig
  colour-order or byte-swap setting.
- The USB CDC REPL prints "Camera OK: 320x240, live preview rotation=270".
- img.flush() publishes JPEG preview frames to the host when the ESP-VISION
  plugin or debug.capture_frame/capture_screen is connected.
- The USB connection enumerates as a COM port (CDC) plus a removable FAT drive
  named ESP_FLASH (MSC). Copy .espdl/.tflite models to the drive root and load
  them as /flash/<name>, for example /flash/espdet_pico_224_224_face.espdl.
  The examples use /sdcard paths; change them to /flash on the K10.
- If camera initialization fails, the LCD shows "CAMERA ERROR" with the reason.

Tuning:
- PREVIEW_ROTATION accepts 0, 90, 180 or 270.
- sensor.set_hmirror()/set_vflip() can correct a mirrored image independently
  of the preview rotation.
"""
