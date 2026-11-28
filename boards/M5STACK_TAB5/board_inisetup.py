# SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
#
# SPDX-License-Identifier: Apache-2.0

MAIN_PY = """\
import time

print("ESP-VISION M5STACK_TAB5 ready (v0.1)")

while True:
    time.sleep_ms(1000)
"""

README_TXT = """\
ESP-VISION M5Stack Tab5 v0.1

This bring-up build provides the USB REPL and EV-MUX only.
Camera and LCD initialization are not enabled yet.
Edit main.py to run your Python vision script.
"""
