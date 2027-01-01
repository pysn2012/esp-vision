UNIHIKER K10 Firmware Guide
===========================

:link_to_translation:`zh_CN:[中文]`

This guide describes how to build, flash, verify and maintain the ESP-VISION firmware for the DFRobot UNIHIKER K10, and how to continue the work on another computer. The K10 port lives on the ``feat/k10`` branch of the ``pysn2012/esp-vision`` fork.

Current Status
--------------

- Board: DFRobot UNIHIKER K10 (DFR0992), ESP32-S3-WROOM-1-N16R8 with 16 MiB flash and 8 MiB octal PSRAM.
- Camera: GC2145 2 MP DVP sensor, native portrait window capture: QVGA (240x320) RGB565.
- Display: ILI9341 240x320 portrait LCD on SPI2 at 40 MHz.
- Audio: NS4168 I2S amplifier with no software shutdown; firmware keeps it silent with a continuous I2S zero stream.
- Verified build: ``1f05da9`` on ``feat/k10``. The LCD shows the live camera preview and the speaker stays silent; the earlier reboot loop, striped display and loud noise are gone. Hardware testing of the later builds confirmed two remaining defects: a landscape QVGA frame can only be shown as a 240x180 strip or sideways, and Windows never mounted the ``ESP_FLASH`` drive because the ESP-IDF JTAG driver claimed its interface. The current branch head outputs a native 240x320 portrait window, defaults to ``PREVIEW_ROTATION = 0``, keeps Ctrl-C responsive during the preview and uses USB PID ``0x4003``; it awaits K10 hardware verification.
- Host transport: USB composite (TinyUSB) with CDC for the host transport/REPL and MSC for a FAT drive (``ESP_FLASH``) used to copy models and files. Wi-Fi/TCP, UVC, H.264, RTSP, SD card, Bluetooth and ESP-NOW are disabled in this bring-up.

Move the Project to Another Computer
------------------------------------

The repository and the GitHub remote are the source of truth. Copying a build directory is neither required nor recommended because ``build/`` is regenerated and is not tracked.

1. Install Git and Python 3.10 or newer. Python is only needed for helper scripts and ``esptool``; firmware compilation runs in GitHub Actions.
2. Clone the fork and check out the K10 branch, including submodules:

.. code-block:: bash

   git clone --recursive https://github.com/pysn2012/esp-vision.git esp-vision
   cd esp-vision
   git checkout feat/k10
   git submodule update --init --recursive

3. If the old computer is available, you can instead copy the whole checkout including the hidden ``.git`` directory and the ``lib/`` submodules, then run ``git status`` and ``git submodule update --init --recursive`` on the new computer.
4. Copy any release backups separately if you need the old firmware binaries; they are stored outside the repository and are not part of the Git history.
5. Optional: install ``esptool`` for flashing with ``python -m pip install esptool``.

Build Firmware
--------------

GitHub Actions (recommended)
~~~~~~~~~~~~~~~~~~~~~~~~~~~~

The workflow ``Firmware - UNIHIKER K10`` builds the firmware in the ``espressif/idf:v5.5.6`` container, so no local ESP-IDF installation is required.

- The workflow runs automatically on every push to ``feat/k10``.
- To start it manually, open the repository's Actions page, select ``Firmware - UNIHIKER K10``, choose ``Run workflow`` and the ``feat/k10`` branch.
- Workflow page: `Firmware - UNIHIKER K10 <https://github.com/pysn2012/esp-vision/actions/workflows/firmware-unihiker-k10.yml>`__.
- Wait for the ``build`` job to finish successfully, then download the ``esp-vision-unihiker-k10`` artifact. Artifacts are kept for 14 days.

The artifact contains the following files, where ``<rev>`` is the first seven characters of the commit SHA:

.. list-table::
   :header-rows: 1
   :widths: 42 58

   * - File
     - Purpose
   * - ``esp-vision-UNIHIKER_K10-<rev>-firmware.bin``
     - Merged image for flashing at offset ``0x0``; this is the normal file to flash.
   * - ``esp-vision-UNIHIKER_K10-<rev>-app.bin``
     - Application image only, for offset ``0x10000``.
   * - ``esp-vision-UNIHIKER_K10-<rev>-bootloader.bin``
     - Bootloader image for offset ``0x0``.
   * - ``esp-vision-UNIHIKER_K10-<rev>-partition-table.bin``
     - Partition table for offset ``0x8000``.
   * - ``esp-vision-UNIHIKER_K10-<rev>-flasher_args.json``
     - Flash offsets and settings used by the build.
   * - ``esp-vision-UNIHIKER_K10-<rev>-sdkconfig``
     - Effective ESP-IDF configuration.
   * - ``esp-vision-UNIHIKER_K10-<rev>-build.log``
     - Complete build log.
   * - ``esp-vision-UNIHIKER_K10-<rev>-main.py``
     - Default ``/main.py`` written on first boot.
   * - ``esp-vision-UNIHIKER_K10-<rev>-README.txt``
     - Default ``/README.txt`` written on first boot.
   * - ``SHA256SUMS``
     - SHA-256 checksums for the artifact files.

The workflow also asserts the critical sdkconfig values: ESP32-S3 target, 16 MiB flash, custom partition table, octal PSRAM, GC2145 support, legacy SCCB I2C driver, USB OTG support, and no USB-Serial/JTAG console on GPIO19/20. In addition, it checks the application image for the CDC and ``UNIHIKER K10 Flash`` MSC strings and fails if the UVC camera string ``ESP-VISION Camera`` is present.

Local build (optional)
~~~~~~~~~~~~~~~~~~~~~~

Use this only when you need to iterate without pushing to GitHub. Install ESP-IDF v5.5.6 and source its ``export.sh`` (Linux/macOS) or ``export.ps1`` (Windows) so that ``idf.py`` is on ``PATH``. On Windows, also install Visual Studio Build Tools with the "Desktop development with C++" workload and the MSVC v143 component, which MicroPython needs to build ``mpy-cross``.

.. code-block:: bash

   idf.py --board UNIHIKER_K10 build
   idf.py --board UNIHIKER_K10 merge-bin

The build output is written to ``build/UNIHIKER_K10/idf5.5/``. The merged image is ``merged-binary.bin`` and the application is ``esp-vision.bin``. The repository-root ``idf.py`` extension verifies the pinned ``lib/micropython`` revision, creates a clean MicroPython build copy, applies ``overlay/micropython/`` and projects ``boards/UNIHIKER_K10/port/`` into it. Do not edit generated files under ``build/``.

Documentation checks
~~~~~~~~~~~~~~~~~~~~

The English and Chinese pages must stay line-for-line parallel. After editing documentation, run:

.. code-block:: bash

   python docs/gen_board_support.py
   python tools/ci/check_docs_format.py
   python tools/ci/check_docs_lang_sync.py
   python tools/ci/check_repository_hygiene.py

Flash the Board
---------------

1. Connect the K10 to the computer with a USB-C data cable. The board exposes a native USB composite device with VID ``303A`` and PID ``4003``: a CDC serial port for the host transport/REPL and an MSC drive named ``ESP_FLASH``. On Windows the CDC function appears as a COM port without a separate driver.
2. Find the port: ``COMx`` on Windows, ``/dev/ttyACM0`` on Linux, or ``/dev/cu.usbmodem*`` on macOS.
3. Hand the running firmware over to the ROM bootloader. The firmware implements the USB reset protocol, but esptool only sends the USB-Serial/JTAG reset sequence by itself for PID ``0x1001``, so pass ``--before usb_reset``:

.. code-block:: bash

   python -m esptool --chip esp32s3 --port <PORT> --before usb_reset --after no_reset chip_id

   The board restarts into download mode and the application port disappears, so esptool ends with a serial error after ``Connecting...``; that is expected. The ROM enumerates as ``USB JTAG/serial debug unit`` (VID ``303A``, PID ``1001``) on a different port. On Windows the new port may not appear while the old device node is still listed: restart that node, ``pnputil /restart-device "USB\VID_303A&PID_4003\<serial>"`` in an administrator prompt or disable and enable it in Device Manager, then look for the new port.

4. Flash the merged image at offset ``0x0`` to the download-mode port without another reset (esptool v5 spells the options ``usb-reset``/``no-reset``/``write-flash``):

.. code-block:: bash

   python -m esptool --chip esp32s3 --port <ROM_PORT> --before no_reset --baud 460800 write_flash 0x0 esp-vision-UNIHIKER_K10-<rev>-firmware.bin

On Linux/macOS, verify the checksums first with ``sha256sum -c SHA256SUMS``; on Windows use ``Get-FileHash``. If the board is blank or the hand-off does not reach download mode, hold the BOOT net (GPIO0) low while resetting or powering on, then release it, and continue with the second command.

To flash the separate images instead, use the offsets from ``flasher_args.json``: bootloader at ``0x0``, partition table at ``0x8000`` and application at ``0x10000``. Never flash ``-app.bin`` at ``0x0``.

The default ``/main.py`` is written only when the file is missing on first boot. Reflashing the firmware does not overwrite an existing ``/main.py``. To restore the default preview after an older application was installed, erase the flash before writing the firmware again:

.. code-block:: bash

   python -m esptool --chip esp32s3 --port <PORT> erase_flash

Then repeat the ``write_flash`` command. Erasing the flash also removes files stored in the FAT partition.

Verify on Hardware
------------------

After flashing, the board resets and runs ``/main.py``. A healthy boot shows the following behavior:

- The speaker stays silent; there is no loud noise or reboot loop.
- The LCD shows a splash screen for about 1.5 seconds with ``ESP-VISION``, ``UNIHIKER K10``, ``display ok`` and the reset cause, for example ``reset: POWERON/BROWNOUT``.
- The LCD then shows the live camera preview filling the portrait panel 1:1 with the scene upright (the GC2145 outputs a native 240x320 window, so the horizontal field of view is cropped to the panel's 3:4 shape); red objects look red and blue objects look blue.
- The USB CDC REPL prints ``ESP-VISION UNIHIKER K10 ready`` and ``Camera OK: 240x320, live preview rotation=0``.
- Ctrl-C in the REPL stops the preview and reaches the ``>>>`` prompt.

The ESP-IDF boot log is written to UART0 (GPIO43 TX, GPIO44 RX, 115200 8N1) when those pins are accessible. The important lines are:

.. code-block:: text

   k10_display: early init: reset reason=... internal free=... largest=... psram free=...
   k10_display: speaker amp held silent by I2S zero stream (... bytes preloaded)
   k10_display: expander ready: config=0x.. output=0x..
   k10_display: vendor ILI9341 init done, MADCTL=0x88
   esp_vision_display: framebuffer ... size=153600 internal=0 dma=1 ...
   esp_vision_camera: camera init: internal free=... largest=... dma largest=... psram free=...
   esp_vision_camera: camera init ok: ...
   [esp-vision] USB MSC LUN0 (ESP_FLASH): ready=1, writer=available
   esp_vision_camera: GC2145 window 480x640 at +560+280, output 240x320
   [esp-vision] camera started: sensor=0x2145 ... output=240x320 ... portrait

``internal=0`` in the framebuffer line confirms that the 153600-byte LCD framebuffer is in PSRAM, leaving internal DMA RAM for the camera.

To check the Python modules, interrupt the running preview with Ctrl-C in the REPL and run:

.. code-block:: python

   import sensor, display, image
   print(sensor.status())
   lcd = display.Display()
   print(lcd.width(), lcd.height())
   lcd.deinit()

The QR code and AprilTag examples are ``example/04-Barcodes/find_qrcodes.py`` and ``example/05-Feature-Detection/find_apriltags.py``. They use ``sensor.snapshot()``, ``img.find_qrcodes()`` or ``img.find_apriltags()`` and ``img.flush()``; they do not require the LCD. Run them from the REPL or copy them to ``/main.py`` after stopping the preview.

USB Drive and Model Transfer
----------------------------

The K10 has no SD slot in this build, so models and other files live on the internal Flash FAT partition. The USB composite exposes that partition as a mass-storage drive named ``ESP_FLASH`` while CDC carries the host transport and REPL. The firmware mounts the same filesystem at ``/`` and ``/flash``, so the drive root is the Python root. Windows binds drivers by VID, PID and interface number: with the ESP32-S3 ROM USB-Serial-JTAG PID ``0x1001`` the ESP-IDF ``idf-driver`` package installs a WinUSB driver (``USB JTAG debug unit``) for ``VID_303A&PID_1001&MI_02``, which is the ROM JTAG interface but also the MSC interface of this CDC+MSC composite, so no disk appeared. The board therefore enumerates with PID ``0x4003``.

1. Connect the K10 with a USB-C data cable and wait for Windows, macOS or Linux to enumerate the CDC port and the ``ESP_FLASH`` volume. The drive letter or mount path is assigned by the host; the volume has about 9 MB of space.
2. Copy ``.espdl`` or ``.tflite`` files to the drive root. For example, copy ``models/espdet/pico/face/espdet_pico_224_224_face.espdl`` from the repository to the drive.
3. Use ``/flash/<file>`` in Python, for example ``espdl.ESPDet("/flash/espdet_pico_224_224_face.espdl", score=0.5, nms=0.7)``. The repository examples use ``/sdcard/...`` paths; change them to ``/flash/...`` on the K10.
4. Keep host and Python writes separate. Reading a model while the drive is mounted is fine, but do not edit the same files from the host and a running Python script at the same time. Stop host copies or safely eject the drive before a script writes files.
5. If no ``ESP_FLASH`` drive appears, interrupt the preview with Ctrl-C and run ``import storage; print(storage.status("flash")}`` in the REPL. The result should report ``state='ready'`` and ``mounted=True``. The firmware auto-recovers interrupted host leases and stale writer state at every boot (the UART prints ``interrupted host lease recovered`` or ``quarantined writer state recovered``). On Windows check Device Manager: the ``UNIHIKER K10 Flash`` interface must use the USB mass-storage driver, not ``USB JTAG debug unit`` (WinUSB); that driver belongs to firmware with PID ``0x1001``, so flash the current build and remove the stale ``USB JTAG debug unit`` device instance if Windows keeps it. Otherwise the UART line ``USB MSC LUN0 (ESP_FLASH): ready=...`` reports readiness and the writer mode; report that line together with the ``storage.status`` output.

Default Application and Tuning
------------------------------

The default application is stored in ``boards/UNIHIKER_K10/board_inisetup.py`` as ``MAIN_PY`` and is frozen into the firmware. On first boot, ``py_inisetup.py`` copies it to ``/main.py`` only if ``/main.py`` does not exist.

- ``PREVIEW_ROTATION = 0`` draws the native 240x320 GC2145 window 1:1 over the panel; the sensor's default orientation is upright on this board. Set it to ``180`` if a unit shows the picture upside down; ``90`` and ``270`` transpose the frame; valid values are ``0``, ``90``, ``180`` and ``270``.
- ``sensor.set_framesize(sensor.QVGA)`` selects 240x320 and ``sensor.QQVGA`` 120x160 on this board (``ESP_VISION_K10_CAMERA_PORTRAIT=1``); with ``ESP_VISION_K10_CAMERA_PORTRAIT=0`` the sensor streams the stock landscape 320x240 and 160x120 frames instead.
- Use ``sensor.set_hmirror()`` and ``sensor.set_vflip()`` to correct a mirrored image independently of the preview rotation.
- ``lcd.write(img, rotation=PREVIEW_ROTATION, fit=True)`` draws the frame; with the native 240x320 window it is neither scaled nor rotated. ``img.flush()`` publishes JPEG preview frames to a connected host and returns immediately when no host is subscribed.
- Ctrl-C stops the preview because the camera capture path services pending interpreter events before each frame; Ctrl-D soft-resets and restarts ``/main.py``.
- The boot splash is a bring-up aid and can be removed from ``MAIN_PY`` once the port is stable.
- To change the default application, edit ``board_inisetup.py``, push to ``feat/k10``, wait for CI, erase the board flash and flash the new firmware. For quick experiments, edit ``/main.py`` directly over the REPL.

Hardware and Implementation Notes
---------------------------------

The official K10 schematic (DFR0992, 11 pages) is the reference for the pin map and for the expander and amplifier wiring.

.. list-table::
   :header-rows: 1
   :widths: 30 70

   * - Function
     - Pins and settings
   * - LCD ILI9341
     - SPI2: MOSI=GPIO21, SCLK=GPIO12, CS=GPIO14, DC=GPIO13, 40 MHz; no GPIO reset (LCD_RST is pulled up); backlight on expander P00.
   * - Camera GC2145
     - DVP: D7=6, D6=15, D5=16, D4=18, D3=9, D2=11, D1=10, D0=8, VSYNC=4, HREF=5, PCLK=17, XCLK=7 at 15 MHz; reset on expander P01.
   * - I2C and expander
     - I2C0 SDA=GPIO47, SCL=GPIO48 at 100 kHz; XL9535 expander at ``0x20``; P00=LCD_BLK, P01=Camera_RST, P05=KeyA, P11=KeyB, P17=UserLed.
   * - Speaker NS4168
     - I2S1: BCLK=GPIO0, LRCLK=GPIO38, SDATA=GPIO45; CTRL tied to 3V3, so the amplifier is always enabled.
   * - USB
     - Native USB D-=GPIO19, D+=GPIO20; TinyUSB CDC and MSC; USB PID ``0x4003`` (see USB Drive and Model Transfer).
   * - Strapping pins
     - GPIO0, GPIO3, GPIO45 and GPIO46 are strapping pins; GPIO0 is shared with the speaker BCLK.

Display
~~~~~~~

The K10 panel is initialized with the vendor ILI9341 register sequence, including both SLPOUT delays, 0x37, the power/VCOM/gamma values and MADCTL ``0x88`` (BGR|MY, matching the vendor rotation 2). Do not add MX: ``0xC8`` would mirror the panel horizontally. The board config sets ``MIRROR_X=0``, ``MIRROR_Y=1``, ``SWAP_XY=0``, ``INVERT_COLOR=0``, ``BGR_ORDER=1`` and ``SWAP_BYTES=1``.

A full frame is sent as one CASET/RASET/RAMWR stream. The panel IO splits the 153600-byte frame into 32 KiB SPI transactions with CS held active, then drains the queue with ``esp_lcd_panel_io_tx_param(io, -1, NULL, 0)``. The framebuffer is allocated 64-byte aligned in PSRAM (``ESP_VISION_LCD_FRAMEBUFFER_IN_PSRAM=1``) and the panel IO sets ``psram_dma_direct`` so SPI DMA reads PSRAM directly; internal DMA remains the fallback. This leaves the internal DMA heap available for the GC2145 camera driver.

Speaker Amplifier
~~~~~~~~~~~~~~~~~

The NS4168 ``CTRL`` pin is tied to 3V3, so there is no software shutdown. Holding the I2S pins low is not enough: the always-enabled amplifier then amplifies floating-pin noise loudly. The firmware instead drives valid Philips I2S frames of zeros continuously on I2S1 (16 kHz, stereo, 16-bit, ``auto_clear=true``, four DMA descriptors of 240 frames, 4096 zero bytes preloaded) and starts this in ``esp_vision_board_early_init()`` at the very beginning of ``app_main()``, before MicroPython, USB, the backlight or the camera. If I2S setup fails, the pins are driven low as a fallback. Do not remove or delay this early initialization.

Camera
~~~~~~

The GC2145 streams a native 240x320 portrait window (QVGA) as RGB565 frames into PSRAM. The board backend programs the crop window with the same register algorithm as the ``set_framesize()`` of esp32-camera's GC2145 driver (subsample mode): a centred 480x640 window subsampled by two for 240x320, and 360x480 by three for the 120x160 QQVGA frame. The pixel count equals the landscape framesize, so the esp32-camera DMA buffers are unchanged and only the reported width/height are relabelled. Its XCLK runs at 15 MHz because the sensor PLL does not lock at 10 MHz. SCCB reuses the board I2C0 bus installed with the legacy driver, and the sensor reset is driven by expander P01. The camera output is big-endian RGB565 and is byte-swapped to the native little-endian format (``ESP_VISION_K10_CAMERA_SWAP_RGB565=1``).

Boot Diagnostics
~~~~~~~~~~~~~~~~

``esp_vision_board_early_init()`` logs the reset reason and the internal/PSRAM heap at the start of ``app_main()``. The default ``main.py`` shows the reset cause on the splash screen: ``POWERON/BROWNOUT`` for ``PWRON_RESET``, ``HARD/PANIC`` for ``HARD_RESET``, ``WDT`` for ``WDT_RESET``, ``DEEPSLEEP`` and ``SOFT``. The camera backend logs the heap before and after ``esp_camera_init()``, and the display core logs the framebuffer address, size and placement.

Troubleshooting
---------------

.. list-table::
   :header-rows: 1
   :widths: 32 68

   * - Symptom
     - Check
   * - No splash and no backlight
     - Confirm the merged image was flashed at ``0x0``; check the ``k10_display: expander ready`` and ``vendor ILI9341 init done`` log lines; verify I2C on GPIO47/48 and that no invalid expander register write was added.
   * - Splash appears, then ``CAMERA ERROR``
     - Read the error on the panel and the ``esp_vision_camera`` log. Check that the framebuffer line shows ``internal=0`` so the camera has internal DMA RAM, and that the GC2145 XCLK is 15 MHz.
   * - Only the top quarter of the image or striped output
     - The firmware predates the single-RAMWR full-frame fix; use ``1f05da9`` or later.
   * - Loud noise, reboot loop or brownout
     - The I2S zero stream is not running. Check for ``speaker amp held silent by I2S zero stream`` in the log and that ``esp_vision_board_early_init()`` is called before other initialization.
   * - Red and blue are swapped
     - Check ``ESP_VISION_LCD_BGR_ORDER`` and MADCTL ``0x88`` for the panel, and ``ESP_VISION_K10_CAMERA_SWAP_RGB565`` for the camera.
   * - Image is upside down or mirrored
     - ``PREVIEW_ROTATION`` defaults to ``0`` for the native 240x320 window; set it to ``180`` if the picture is upside down, and use ``sensor.set_hmirror()`` or ``sensor.set_vflip()`` for mirroring.
   * - The REPL ignores Ctrl-C while the preview runs
     - Firmware older than this revision never serviced interpreter events in the capture path. Press RESET, send Ctrl-C during the boot splash and flash the current firmware.
   * - A script run from the host fails with ``camera error: ESP_FAIL`` in ``sensor.skip_frames()``
     - Firmware older than this revision re-opened the camera with a stale S3 GDMA trigger after the LCD had been used, so no frame arrived. Flash the current firmware; the esp32-camera S3 GDMA lifecycle patch is applied at build time.
   * - ``display.Display()`` raises an error
     - Check the expander log and I2C wiring. The vendor ``0x2A`` expander write is rejected by the XL9535 and must not be re-added.
   * - The old application still runs after flashing
     - ``/main.py`` already exists. Erase the flash and reflash, or remove ``/main.py`` over the REPL.
   * - No USB port appears
     - Use a USB-C data cable, not a charge-only cable. On Windows look for VID ``303A`` and PID ``4003``. If the board is in download mode, it enumerates as ``USB JTAG/serial debug unit`` on a different port; if Windows still lists the old port but not the new one, restart the old device node (see Flash the Board).
   * - No ``ESP_FLASH`` drive
     - The Flash partition is unmounted, the host has not assigned a drive letter, or Windows bound ``USB JTAG debug unit`` (WinUSB) to the mass-storage interface; that happens with firmware that used PID ``0x1001`` (see USB Drive and Model Transfer). Check ``storage.status("flash")`` and the UART ``USB MSC LUN0`` line, verify VID ``303A``/PID ``4003`` in Device Manager, assign a letter in Disk Management and flash the current build. Older K10 builds enabled UVC by default (PID ``0x1021``); the current build uses CDC+MSC only.
   * - CI artifact is missing
     - Artifacts expire after 14 days. Re-run the workflow from the Actions page or push a new commit to ``feat/k10``.

Versioning and Backups
----------------------

The K10 work follows a per-task workflow: CI must be green, the change must be verified on the K10, and only then is a version tag and backup created. Existing tags are ``v0.4-alpha`` (``32903c1``), ``v0.4.1-alpha`` (``4ddc129``) and ``v0.5-alpha`` (``ad5789d``). Build ``1f05da9`` is verified on hardware (display and audio work; the landscape-only preview and the missing ``ESP_FLASH`` drive were traced afterwards). The current branch head carries the native portrait camera window, the interruptible preview, the USB PID change and the USB drive writer self-recovery, and becomes the next tag candidate once verified on hardware.

Keep release backups outside the repository, for example in a sibling ``esp-vision-releases/<tag>/`` directory, with the source archive, the downloaded CI artifact and a short ``BACKUP.txt`` recording the tag, commit, build result and hardware verification. To create a tag after verification:

.. code-block:: bash

   git tag -a v0.6-alpha -m "UNIHIKER K10 live preview and speaker silence"
   git push origin v0.6-alpha

Repository Map
--------------

.. list-table::
   :header-rows: 1
   :widths: 40 60

   * - Path
     - Purpose
   * - ``boards/UNIHIKER_K10/boardconfig.h``
     - Pin map, camera/LCD/speaker settings and feature switches.
   * - ``boards/UNIHIKER_K10/display.c``
     - Expander bring-up, I2S speaker silence, early board hook and vendor ILI9341 backend.
   * - ``boards/UNIHIKER_K10/camera.c``
     - GC2145 DVP backend, SCCB reuse and heap diagnostics.
   * - ``boards/UNIHIKER_K10/board_inisetup.py``
     - Default ``MAIN_PY`` and ``README_TXT`` written on first boot.
   * - ``boards/UNIHIKER_K10/port/``
     - MicroPython board files: ``mpconfigboard.h``, ``mpconfigboard.cmake``, ``sdkconfig.k10``, ``sdkconfig.board``, partition table and ``board.json``.
   * - ``platform/display.c``
     - Shared display core, including the PSRAM-first framebuffer allocation.
   * - ``platform/main.c``
     - Weak ``esp_vision_board_early_init()`` hook called at the start of ``app_main()``.
   * - ``overlay/micropython/ports/esp32/esp32_common.cmake``
     - Adds ``esp_driver_i2s`` to the ESP-IDF components.
   * - ``.github/workflows/firmware-unihiker-k10.yml``
     - K10 CI build, sdkconfig and USB composite assertions, and artifact packaging.
   * - ``docs/en/how-to/unihiker-k10.rst``, ``docs/zh_CN/how-to/unihiker-k10.rst``
     - This guide in English and Chinese.
   * - ``docs/board_model.py``
     - Board image and capability metadata used by the generated board support table.
