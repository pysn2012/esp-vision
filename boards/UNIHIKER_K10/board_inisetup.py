# SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
#
# SPDX-License-Identifier: Apache-2.0

MAIN_PY = """\
import time

print("ESP-VISION UNIHIKER_K10 ready")
print("v0.1-alpha: display and camera backends are not enabled yet")

while True:
    time.sleep_ms(1000)
"""

README_TXT = """\
ESP-VISION UNIHIKER K10

This is the initial board bring-up build. Display and camera support are
added in the next tasks. Use the ESP-VISION VSCode extension or the USB CDC
REPL to run scripts.
"""
