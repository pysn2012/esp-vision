UNIHIKER K10 固件指南
===========================

:link_to_translation:`en:[English]`

本指南说明如何为 DFRobot UNIHIKER K10 构建、烧录、验证和维护 ESP-VISION 固件，以及如何在另一台电脑上继续开发。K10 移植位于 ``pysn2012/esp-vision`` fork 的 ``feat/k10`` 分支。

当前状态
--------------

- 开发板：DFRobot UNIHIKER K10（DFR0992），ESP32-S3-WROOM-1-N16R8，16 MiB Flash 和 8 MiB Octal PSRAM。
- 摄像头：GC2145 200 万像素 DVP 传感器，原生竖屏窗口采集：QVGA（240x320）RGB565。
- 显示屏：ILI9341 240x320 竖屏 LCD，SPI2，40 MHz。
- 音频：NS4168 I2S 功放，没有软件关断；固件通过持续输出 I2S 零数据流使其保持静音。
- 已验证构建：``feat/k10`` 上的 ``1f05da9``。LCD 正常显示实时摄像头预览，扬声器保持静音；之前的反复重启、条纹显示和巨大噪声均已消失。后续构建的硬件实测确认了两个遗留缺陷：横向 QVGA 画面只能以 240x180 黑边条带或横躺方式显示；由于乐鑫 IDF 的 JTAG 驱动抢占了 MSC 接口，Windows 从未挂载 ``ESP_FLASH`` 磁盘。当前分支头部改为输出原生 240x320 竖屏窗口、默认 ``PREVIEW_ROTATION = 0``、预览期间可响应 Ctrl-C，并使用 USB PID ``0x4003``；等待 K10 硬件验证。
- 主机传输：TinyUSB 复合设备，CDC 用于主机传输/REPL，MSC 用于复制模型和文件的 FAT 盘（``ESP_FLASH``）。本次移植未启用 Wi-Fi/TCP、UVC、H.264、RTSP、SD 卡、蓝牙和 ESP-NOW。

将项目迁移到另一台电脑
------------------------------------

仓库和 GitHub 远程是唯一可信来源。不需要也不建议复制构建目录，因为 ``build/`` 会重新生成且不受版本控制。

1. 安装 Git 和 Python 3.10 或更高版本。Python 仅用于辅助脚本和 ``esptool``；固件编译在 GitHub Actions 中完成。
2. 克隆 fork 并检出 K10 分支，同时初始化子模块：

.. code-block:: bash

   git clone --recursive https://github.com/pysn2012/esp-vision.git esp-vision
   cd esp-vision
   git checkout feat/k10
   git submodule update --init --recursive

3. 如果旧电脑仍可用，也可以复制整个工作副本（包括隐藏的 ``.git`` 目录和 ``lib/`` 子模块），然后在新电脑上运行 ``git status`` 和 ``git submodule update --init --recursive``。
4. 如果需要旧固件二进制文件，请单独复制发布备份；它们保存在仓库之外，不属于 Git 历史。
5. 可选：安装 ``esptool`` 用于烧录：``python -m pip install esptool``。

构建固件
--------------

GitHub Actions（推荐）
~~~~~~~~~~~~~~~~~~~~~~~~~~~~

工作流 ``Firmware - UNIHIKER K10`` 在 ``espressif/idf:v5.5.6`` 容器中构建固件，因此不需要在本地安装 ESP-IDF。

- 每次推送到 ``feat/k10`` 都会自动运行该工作流。
- 如需手动启动，打开仓库的 Actions 页面，选择 ``Firmware - UNIHIKER K10``，点击 ``Run workflow`` 并选择 ``feat/k10`` 分支。
- 工作流页面：`Firmware - UNIHIKER K10 <https://github.com/pysn2012/esp-vision/actions/workflows/firmware-unihiker-k10.yml>`__。
- 等待 ``build`` 任务成功完成，然后下载 ``esp-vision-unihiker-k10`` artifact。Artifact 保留 14 天。

Artifact 包含以下文件，其中 ``<rev>`` 是提交 SHA 的前七个字符：

.. list-table::
   :header-rows: 1
   :widths: 42 58

   * - 文件
     - 用途
   * - ``esp-vision-UNIHIKER_K10-<rev>-firmware.bin``
     - 合并镜像，烧录到偏移 ``0x0``；通常烧录此文件。
   * - ``esp-vision-UNIHIKER_K10-<rev>-app.bin``
     - 仅应用程序镜像，烧录到偏移 ``0x10000``。
   * - ``esp-vision-UNIHIKER_K10-<rev>-bootloader.bin``
     - Bootloader 镜像，烧录到偏移 ``0x0``。
   * - ``esp-vision-UNIHIKER_K10-<rev>-partition-table.bin``
     - 分区表，烧录到偏移 ``0x8000``。
   * - ``esp-vision-UNIHIKER_K10-<rev>-flasher_args.json``
     - 构建使用的烧录偏移和设置。
   * - ``esp-vision-UNIHIKER_K10-<rev>-sdkconfig``
     - 实际生效的 ESP-IDF 配置。
   * - ``esp-vision-UNIHIKER_K10-<rev>-build.log``
     - 完整构建日志。
   * - ``esp-vision-UNIHIKER_K10-<rev>-main.py``
     - 首次启动时写入的默认 ``/main.py``。
   * - ``esp-vision-UNIHIKER_K10-<rev>-README.txt``
     - 首次启动时写入的默认 ``/README.txt``。
   * - ``SHA256SUMS``
     - Artifact 文件的 SHA-256 校验和。

工作流还会校验关键 sdkconfig 值：ESP32-S3 目标、16 MiB Flash、自定义分区表、Octal PSRAM、GC2145 支持、旧版 SCCB I2C 驱动、USB OTG 支持，以及 GPIO19/20 上不启用 USB-Serial/JTAG 控制台。此外，它还会检查应用程序镜像中是否存在 CDC 和 ``UNIHIKER K10 Flash`` 的 MSC 字符串，并在存在 UVC 相机字符串 ``ESP-VISION Camera`` 时失败。

本地构建（可选）
~~~~~~~~~~~~~~~~~~~~~~

仅在需要不推送到 GitHub 就进行迭代时使用。安装 ESP-IDF v5.5.6 并 source 其 ``export.sh``（Linux/macOS）或 ``export.ps1``（Windows），使 ``idf.py`` 位于 ``PATH`` 中。Windows 上还需安装 Visual Studio Build Tools 的“使用 C++ 的桌面开发”工作负载和 MSVC v143 组件，MicroPython 需要它们来构建 ``mpy-cross``。

.. code-block:: bash

   idf.py --board UNIHIKER_K10 build
   idf.py --board UNIHIKER_K10 merge-bin

构建输出写入 ``build/UNIHIKER_K10/idf5.5/``。合并镜像为 ``merged-binary.bin``，应用程序为 ``esp-vision.bin``。仓库根目录的 ``idf.py`` 扩展会校验固定的 ``lib/micropython`` 版本，创建干净的 MicroPython 构建副本，应用 ``overlay/micropython/``，并将 ``boards/UNIHIKER_K10/port/`` 投射到其中。不要编辑 ``build/`` 下的生成文件。

文档检查
~~~~~~~~~~~~~~~~~~~~

英文和中文页面必须逐行对应。编辑文档后运行：

.. code-block:: bash

   python docs/gen_board_support.py
   python tools/ci/check_docs_format.py
   python tools/ci/check_docs_lang_sync.py
   python tools/ci/check_repository_hygiene.py

烧录开发板
---------------

1. 使用 USB-C 数据线将 K10 连接到电脑。开发板会枚举为原生 USB 复合设备，VID 为 ``303A``，PID 为 ``4003``：一个用于主机传输/REPL 的 CDC 串口，以及一个名为 ``ESP_FLASH`` 的 MSC 磁盘。在 Windows 上，CDC 功能会显示为 COM 端口，无需额外驱动。
2. 查找端口：Windows 上为 ``COMx``，Linux 上为 ``/dev/ttyACM0``，macOS 上为 ``/dev/cu.usbmodem*``。
3. 将运行中的固件交还给 ROM 引导加载程序。固件实现了 USB 复位协议，但 esptool 只在 PID 为 ``0x1001`` 时才自动发送 USB-Serial/JTAG 复位序列，因此请按示例传入 ``--before usb_reset``：

.. code-block:: bash

   python -m esptool --chip esp32s3 --port <PORT> --before usb_reset --after no_reset chip_id

   开发板随后重启进入下载模式，应用端口消失，因此 esptool 会在 ``Connecting...`` 之后以串口错误结束；这是预期现象。ROM 会以 ``USB JTAG/serial debug unit``（VID ``303A``，PID ``1001``）的身份枚举到另一个端口。在 Windows 上，旧设备节点仍被列出时新端口可能不会出现：请重启该节点（在管理员终端执行 ``pnputil /restart-device "USB\VID_303A&PID_4003\<serial>"``，或在设备管理器中先禁用再启用），然后查找新端口。

4. 将合并镜像烧录到偏移 ``0x0``，目标为下载模式端口，且不再复位（esptool v5 的选项写作 ``usb-reset``/``no-reset``/``write-flash``）：

.. code-block:: bash

   python -m esptool --chip esp32s3 --port <ROM_PORT> --before no_reset --baud 460800 write_flash 0x0 esp-vision-UNIHIKER_K10-<rev>-firmware.bin

在 Linux/macOS 上先用 ``sha256sum -c SHA256SUMS`` 校验校验和；在 Windows 上使用 ``Get-FileHash``。如果开发板为空白，或交接未能进入下载模式，请在复位或上电时拉低 BOOT 网络（GPIO0），然后释放，并继续执行第二条命令。

如果改为分别烧录各镜像，请使用 ``flasher_args.json`` 中的偏移：bootloader 位于 ``0x0``，分区表位于 ``0x8000``，应用程序位于 ``0x10000``。切勿将 ``-app.bin`` 烧录到 ``0x0``。

默认 ``/main.py`` 仅在首次启动且文件不存在时写入。重新烧录固件不会覆盖已有的 ``/main.py``。如果之前安装过旧应用，要恢复默认预览，请在再次写入固件前擦除 Flash：

.. code-block:: bash

   python -m esptool --chip esp32s3 --port <PORT> erase_flash

然后重复 ``write_flash`` 命令。擦除 Flash 也会删除 FAT 分区中保存的文件。

在硬件上验证
------------------

烧录后，开发板复位并运行 ``/main.py``。正常启动应表现为：

- 扬声器保持静音；没有巨大噪声或反复重启。
- LCD 显示约 1.5 秒的启动画面，包含 ``ESP-VISION``、``UNIHIKER K10``、``display ok`` 和复位原因，例如 ``reset: POWERON/BROWNOUT``。
- 随后 LCD 显示实时摄像头预览：画面 1:1 填满竖屏且方向正向（GC2145 输出原生 240x320 窗口，水平视场按面板的 3:4 比例裁剪）；红色物体显示为红色，蓝色物体显示为蓝色。
- USB CDC REPL 打印 ``ESP-VISION UNIHIKER K10 ready`` 和 ``Camera OK: 240x320, live preview rotation=0``。
- 在 REPL 中按 Ctrl-C 可中断预览并回到 ``>>>`` 提示符。

如果相关引脚可访问，ESP-IDF 启动日志会输出到 UART0（GPIO43 TX、GPIO44 RX，115200 8N1）。关键日志行包括：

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

framebuffer 行中的 ``internal=0`` 表明 153600 字节的 LCD 帧缓冲位于 PSRAM，从而为摄像头保留内部 DMA RAM。

要检查 Python 模块，在 REPL 中按 Ctrl-C 中断正在运行的预览，然后执行：

.. code-block:: python

   import sensor, display, image
   print(sensor.status())
   lcd = display.Display()
   print(lcd.width(), lcd.height())
   lcd.deinit()

二维码和 AprilTag 示例分别为 ``example/04-Barcodes/find_qrcodes.py`` 和 ``example/05-Feature-Detection/find_apriltags.py``。它们使用 ``sensor.snapshot()``、``img.find_qrcodes()`` 或 ``img.find_apriltags()`` 以及 ``img.flush()``，不依赖 LCD。停止预览后，可在 REPL 中运行它们，或复制到 ``/main.py``。

U 盘与模型传输
----------------------------

本次移植中 K10 没有 SD 卡槽，因此模型和其他文件存放在片内 Flash FAT 分区。USB 复合设备将该分区暴露为名为 ``ESP_FLASH`` 的大容量存储盘，同时由 CDC 承载主机传输和 REPL。固件将同一文件系统挂载在 ``/`` 和 ``/flash``，因此磁盘根目录就是 Python 的根目录。Windows 按 VID、PID 和接口编号绑定驱动：若使用 ESP32-S3 ROM USB-Serial-JTAG 的 PID ``0x1001``，乐鑫 IDF 的 ``idf-driver`` 安装包会为 ``VID_303A&PID_1001&MI_02`` 安装 WinUSB 驱动（``USB JTAG debug unit``），该编号既是 ROM 的 JTAG 接口，也是本 CDC+MSC 复合设备的 MSC 接口，因此磁盘不会出现。开发板因此使用 PID ``0x4003`` 枚举。

1. 使用 USB-C 数据线连接 K10，等待 Windows、macOS 或 Linux 枚举出 CDC 端口和 ``ESP_FLASH`` 卷。盘符或挂载路径由主机分配；该卷约有 9 MB 空间。
2. 将 ``.espdl`` 或 ``.tflite`` 文件复制到磁盘根目录。例如，将仓库中的 ``models/espdet/pico/face/espdet_pico_224_224_face.espdl`` 复制到该磁盘。
3. 在 Python 中使用 ``/flash/<file>``，例如 ``espdl.ESPDet("/flash/espdet_pico_224_224_face.espdl", score=0.5, nms=0.7)``。仓库示例使用 ``/sdcard/...`` 路径；在 K10 上请改为 ``/flash/...``。
4. 避免主机和 Python 同时写入。磁盘挂载期间读取模型没有问题，但不要让主机和正在运行的 Python 脚本同时编辑同一文件。脚本需要写文件前，请停止主机端复制或安全弹出磁盘。
5. 如果未出现 ``ESP_FLASH`` 磁盘，请在 REPL 中按 Ctrl-C 中断预览并运行 ``import storage; print(storage.status("flash")}``。结果应显示 ``state='ready'`` 和 ``mounted=True``。固件在每次启动时会自动恢复中断的主机租约和残留的写入器状态（UART 会打印 ``interrupted host lease recovered`` 或 ``quarantined writer state recovered``）。在 Windows 上检查设备管理器：``UNIHIKER K10 Flash`` 接口必须使用 USB 大容量存储驱动，而不是 ``USB JTAG debug unit``（WinUSB）；该驱动属于 PID 为 ``0x1001`` 的旧固件，请烧录当前构建，如 Windows 仍保留该设备实例，请删除 ``USB JTAG debug unit`` 设备实例。否则 UART 日志行 ``USB MSC LUN0 (ESP_FLASH): ready=...`` 会报告就绪状态和写入器模式，请把该行连同 ``storage.status`` 输出一起反馈。

默认应用与调优
------------------------------

默认应用以 ``MAIN_PY`` 的形式保存在 ``boards/UNIHIKER_K10/board_inisetup.py`` 中，并冻结进固件。首次启动时，``py_inisetup.py`` 仅在 ``/main.py`` 不存在时将其写入 ``/main.py``。

- ``PREVIEW_ROTATION = 0`` 把 GC2145 的原生 240x320 窗口 1:1 画到面板上；传感器在该板卡上的默认方向是正向。如果个别机型画面上下颠倒，将其改为 ``180``；``90`` 和 ``270`` 会转置画面；有效值为 ``0``、``90``、``180`` 和 ``270``。
- 在该板卡上 ``sensor.set_framesize(sensor.QVGA)`` 选择 240x320，``sensor.QQVGA`` 选择 120x160（``ESP_VISION_K10_CAMERA_PORTRAIT=1``）；若设为 ``ESP_VISION_K10_CAMERA_PORTRAIT=0``，传感器改为输出标准的横向 320x240 和 160x120 画面。
- 使用 ``sensor.set_hmirror()`` 和 ``sensor.set_vflip()`` 可独立于预览旋转修正镜像画面。
- ``lcd.write(img, rotation=PREVIEW_ROTATION, fit=True)`` 负责绘制画面；使用原生 240x320 窗口时不缩放也不旋转。``img.flush()`` 向已连接的主机发布 JPEG 预览帧，没有主机订阅时会立即返回。
- Ctrl-C 能中断预览，因为摄像头采集路径在每帧之前都会处理挂起的解释器事件；Ctrl-D 软复位并重新启动 ``/main.py``。
- 启动画面是移植阶段的辅助手段，移植稳定后可从 ``MAIN_PY`` 中移除。
- 要修改默认应用，编辑 ``board_inisetup.py``，推送到 ``feat/k10``，等待 CI 完成，擦除开发板 Flash 后烧录新固件。快速实验可直接通过 REPL 编辑 ``/main.py``。

硬件与实现说明
---------------------------------

官方 K10 原理图（DFR0992，共 11 页）是引脚映射、IO 扩展器和功放接线的参考依据。

.. list-table::
   :header-rows: 1
   :widths: 30 70

   * - 功能
     - 引脚与设置
   * - LCD ILI9341
     - SPI2：MOSI=GPIO21，SCLK=GPIO12，CS=GPIO14，DC=GPIO13，40 MHz；无 GPIO 复位（LCD_RST 上拉）；背光由扩展器 P00 控制。
   * - 摄像头 GC2145
     - DVP：D7=6，D6=15，D5=16，D4=18，D3=9，D2=11，D1=10，D0=8，VSYNC=4，HREF=5，PCLK=17，XCLK=7（15 MHz）；复位由扩展器 P01 控制。
   * - I2C 与扩展器
     - I2C0 SDA=GPIO47，SCL=GPIO48，100 kHz；XL9535 扩展器地址 ``0x20``；P00=LCD_BLK，P01=Camera_RST，P05=KeyA，P11=KeyB，P17=UserLed。
   * - 扬声器 NS4168
     - I2S1：BCLK=GPIO0，LRCLK=GPIO38，SDATA=GPIO45；CTRL 接 3V3，因此功放始终使能。
   * - USB
     - 原生 USB D-=GPIO19，D+=GPIO20；TinyUSB CDC 和 MSC；USB PID ``0x4003``（见“U 盘与模型传输”）。
   * - Strapping 引脚
     - GPIO0、GPIO3、GPIO45 和 GPIO46 是 strapping 引脚；GPIO0 与扬声器 BCLK 共用。

显示
~~~~~~~

K10 面板使用厂商 ILI9341 寄存器序列初始化，包括两次 SLPOUT 延时、0x37、电源/VCOM/gamma 值以及 MADCTL ``0x88``（BGR|MY，与厂商 rotation 2 一致）。不要添加 MX：``0xC8`` 会使面板水平镜像。板级配置设置 ``MIRROR_X=0``、``MIRROR_Y=1``、``SWAP_XY=0``、``INVERT_COLOR=0``、``BGR_ORDER=1`` 和 ``SWAP_BYTES=1``。

整帧通过一次 CASET/RASET/RAMWR 流发送。Panel IO 将 153600 字节的帧拆分为 32 KiB 的 SPI 事务并保持 CS 有效，然后通过 ``esp_lcd_panel_io_tx_param(io, -1, NULL, 0)`` 排空队列。帧缓冲以 64 字节对齐分配在 PSRAM 中（``ESP_VISION_LCD_FRAMEBUFFER_IN_PSRAM=1``），Panel IO 设置 ``psram_dma_direct``，使 SPI DMA 直接读取 PSRAM；内部 DMA 作为回退。这样可为 GC2145 摄像头驱动保留内部 DMA 堆。

扬声器功放
~~~~~~~~~~~~~~~~~

NS4168 的 ``CTRL`` 引脚接 3V3，因此没有软件关断。仅将 I2S 引脚拉低并不够：始终使能的功放会放大浮空引脚噪声，产生很大声响。固件改为在 I2S1 上持续输出有效的 Philips I2S 零数据帧（16 kHz、立体声、16 位、``auto_clear=true``、4 个 240 帧的 DMA 描述符、预加载 4096 字节零数据），并在 ``app_main()`` 最开始的 ``esp_vision_board_early_init()`` 中启动，早于 MicroPython、USB、背光和摄像头。如果 I2S 初始化失败，则将引脚拉低作为回退。不要移除或推迟这一早期初始化。

摄像头
~~~~~~

GC2145 以 RGB565 格式把原生 240x320 竖屏窗口（QVGA）输出到 PSRAM。板级后端使用与 esp32-camera GC2145 驱动 ``set_framesize()``（抽样模式）相同的寄存器算法设置裁剪窗口：240x320 使用居中的 480x640 窗口二分抽样，120x160 的 QQVGA 使用 360x480 窗口三分抽样。像素数与横向帧尺寸相同，因此 esp32-camera 的 DMA 缓冲保持不变，只是重新标注上报的宽高。其 XCLK 运行在 15 MHz，因为传感器 PLL 在 10 MHz 下无法锁定。SCCB 复用使用旧版驱动安装的板级 I2C0 总线，传感器复位由扩展器 P01 驱动。摄像头输出为大端 RGB565，会被字节交换为原生小端格式（``ESP_VISION_K10_CAMERA_SWAP_RGB565=1``）。

启动诊断
~~~~~~~~~~~~~~~~

``esp_vision_board_early_init()`` 在 ``app_main()`` 开始时记录复位原因以及内部/PSRAM 堆信息。默认 ``main.py`` 在启动画面显示复位原因：``PWRON_RESET`` 显示为 ``POWERON/BROWNOUT``，``HARD_RESET`` 显示为 ``HARD/PANIC``，``WDT_RESET`` 显示为 ``WDT``，另有 ``DEEPSLEEP`` 和 ``SOFT``。摄像头后端在 ``esp_camera_init()`` 前后记录堆信息，显示核心记录帧缓冲的地址、大小和位置。

故障排查
---------------

.. list-table::
   :header-rows: 1
   :widths: 32 68

   * - 现象
     - 检查
   * - 没有启动画面，背光不亮
     - 确认合并镜像烧录在 ``0x0``；检查 ``k10_display: expander ready`` 和 ``vendor ILI9341 init done`` 日志；验证 GPIO47/48 上的 I2C，并确认没有加入无效的扩展器寄存器写入。
   * - 出现启动画面，随后显示 ``CAMERA ERROR``
     - 查看面板上的错误和 ``esp_vision_camera`` 日志。确认 framebuffer 行显示 ``internal=0``，使摄像头有可用的内部 DMA RAM，并确认 GC2145 XCLK 为 15 MHz。
   * - 只显示图像顶部四分之一或出现条纹
     - 固件早于单次 RAMWR 整帧修复；请使用 ``1f05da9`` 或更新版本。
   * - 巨大噪声、反复重启或 brownout
     - I2S 零数据流未运行。检查日志中是否有 ``speaker amp held silent by I2S zero stream``，并确认 ``esp_vision_board_early_init()`` 在其他初始化之前被调用。
   * - 红色和蓝色互换
     - 检查面板的 ``ESP_VISION_LCD_BGR_ORDER`` 和 MADCTL ``0x88``，以及摄像头的 ``ESP_VISION_K10_CAMERA_SWAP_RGB565``。
   * - 画面上下颠倒或镜像
     - ``PREVIEW_ROTATION`` 默认为 ``0`` 以显示原生 240x320 窗口；如果画面上下颠倒则设为 ``180``，镜像时使用 ``sensor.set_hmirror()`` 或 ``sensor.set_vflip()``。
   * - 预览运行期间 REPL 不响应 Ctrl-C
     - 早于本次修订的固件不会在采集路径中处理解释器事件。请按 RESET，在启动画面期间发送 Ctrl-C，然后烧录当前固件。
   * - 从主机运行脚本时 ``sensor.skip_frames()`` 报 ``camera error: ESP_FAIL``
     - 早于本次修订的固件在 LCD 使用过后重新打开摄像头时，S3 的 GDMA 触发源仍是旧通道，因此收不到帧。请烧录当前固件；esp32-camera 的 S3 GDMA 生命周期补丁会在构建时应用。
   * - ``display.Display()`` 抛出异常
     - 检查扩展器日志和 I2C 接线。厂商的 ``0x2A`` 扩展器写入会被 XL9535 拒绝，不得重新加入。
   * - 烧录后仍运行旧应用
     - ``/main.py`` 已存在。擦除 Flash 后重新烧录，或通过 REPL 删除 ``/main.py``。
   * - 没有出现 USB 端口
     - 使用 USB-C 数据线，而不是仅充电线。Windows 上查找 VID ``303A`` 和 PID ``4003``。如果开发板处于下载模式，会枚举为 ``USB JTAG/serial debug unit`` 并使用另一个端口；如果 Windows 仍列出旧端口而没有新端口，请重启旧设备节点（见“烧录开发板”）。
   * - 没有出现 ``ESP_FLASH`` 磁盘
     - Flash 分区未挂载、主机未分配盘符，或 Windows 为大容量存储接口绑定了 ``USB JTAG debug unit``（WinUSB）；后者出现在使用 PID ``0x1001`` 的固件上（见“U 盘与模型传输”）。检查 ``storage.status("flash")`` 和 UART 的 ``USB MSC LUN0`` 日志，在设备管理器中确认 VID ``303A``/PID ``4003``，在磁盘管理中分配盘符，并烧录当前构建。旧版 K10 构建默认启用 UVC（PID ``0x1021``）；当前构建仅使用 CDC+MSC。
   * - 找不到 CI artifact
     - Artifact 在 14 天后过期。请在 Actions 页面重新运行工作流，或向 ``feat/k10`` 推送新提交。

版本与备份
----------------------

K10 工作遵循按任务推进的流程：CI 必须通过，变更必须在 K10 上验证，之后才创建版本标签和备份。现有标签为 ``v0.4-alpha``（``32903c1``）、``v0.4.1-alpha``（``4ddc129``）和 ``v0.5-alpha``（``ad5789d``）。构建 ``1f05da9`` 已通过硬件验证（显示与音频正常；只能横向预览和缺少 ``ESP_FLASH`` 磁盘的问题随后被定位）。当前分支头部包含原生竖屏摄像头窗口、可中断的预览、USB PID 变更和 USB 盘写入器自恢复，验证通过后即为下一个标签的候选版本。

将发布备份保存在仓库之外，例如同级的 ``esp-vision-releases/<tag>/`` 目录，包含源码归档、下载的 CI artifact，以及记录标签、提交、构建结果和硬件验证情况的简短 ``BACKUP.txt``。验证通过后创建标签：

.. code-block:: bash

   git tag -a v0.6-alpha -m "UNIHIKER K10 live preview and speaker silence"
   git push origin v0.6-alpha

仓库文件地图
--------------

.. list-table::
   :header-rows: 1
   :widths: 40 60

   * - 路径
     - 用途
   * - ``boards/UNIHIKER_K10/boardconfig.h``
     - 引脚映射、摄像头/LCD/扬声器设置和功能开关。
   * - ``boards/UNIHIKER_K10/display.c``
     - 扩展器初始化、I2S 扬声器静音、板级早期钩子和厂商 ILI9341 后端。
   * - ``boards/UNIHIKER_K10/camera.c``
     - GC2145 DVP 后端、SCCB 复用和堆诊断。
   * - ``boards/UNIHIKER_K10/board_inisetup.py``
     - 首次启动时写入的默认 ``MAIN_PY`` 和 ``README_TXT``。
   * - ``boards/UNIHIKER_K10/port/``
     - MicroPython 板级文件：``mpconfigboard.h``、``mpconfigboard.cmake``、``sdkconfig.k10``、``sdkconfig.board``、分区表和 ``board.json``。
   * - ``platform/display.c``
     - 共享显示核心，包括 PSRAM 优先的帧缓冲分配。
   * - ``platform/main.c``
     - 在 ``app_main()`` 开始时调用的弱符号 ``esp_vision_board_early_init()`` 钩子。
   * - ``overlay/micropython/ports/esp32/esp32_common.cmake``
     - 将 ``esp_driver_i2s`` 加入 ESP-IDF 组件。
   * - ``.github/workflows/firmware-unihiker-k10.yml``
     - K10 CI 构建、sdkconfig 与 USB 复合设备断言和 artifact 打包。
   * - ``docs/en/how-to/unihiker-k10.rst``、``docs/zh_CN/how-to/unihiker-k10.rst``
     - 本指南的英文和中文版本。
   * - ``docs/board_model.py``
     - 生成的开发板支持表使用的板级图片和能力元数据。
