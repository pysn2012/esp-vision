# SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
#
# SPDX-License-Identifier: Apache-2.0

MAIN_PY = """\
import time

print("ESP-VISION UNIHIKER K10 ready")

while True:
    time.sleep_ms(1000)
"""

README_TXT = """\
ESP-VISION UNIHIKER K10

Edit main.py to run your Python vision script.
Use the ESP-VISION VSCode extension to run scripts and preview frames.
The default main.py keeps the board idle so host tools can take control.

Notes for this board:
- The GC2145 sensor streams a native 240x320 portrait window (a centred 3:4
  crop of its array), so sensor.QVGA frames fill the 240x320 ILI9341 panel
  1:1 with the scene upright; no rotation kwarg is needed.
- If the picture shows upside down on your unit, use sensor.set_hmirror()
  and/or sensor.set_vflip() to correct it.
- sensor.QQVGA selects 120x160 (unverified on this board).
- The USB connection enumerates as a COM port (CDC) plus a removable FAT
  drive named ESP_FLASH (MSC). Copy .espdl/.tflite models to the drive root
  and load them as /flash/<name>, for example
  /flash/espdet_pico_224_224_face.espdl.
  The upstream examples use /sdcard paths; change them to /flash on the K10.
"""
