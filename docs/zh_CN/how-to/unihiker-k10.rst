UNIHIKER K10 固件指南
===========================

:link_to_translation:`en:[English]`

本指南说明如何为 DFRobot UNIHIKER K10 构建、烧录、验证和调校 ESP-VISION 固件。

开发板概览
--------------

- 开发板：DFRobot UNIHIKER K10（DFR0992），ESP32-S3-WROOM-1-N16R8，16 MiB Flash 和 8 MiB Octal PSRAM。
- 摄像头：GC2145 200 万像素 DVP 传感器，原生竖屏窗口采集：QVGA（240x320）RGB565。
- 显示屏：ILI9341 240x320 竖屏 LCD，SPI2，40 MHz。
- 音频：NS4168 I2S 功放，没有软件关断引脚；固件通过持续输出 I2S 零数据流使其保持静音。
- 主机传输：TinyUSB 复合设备，CDC 用于主机传输/REPL，MSC 用于复制模型和文件的 FAT 盘（``ESP_FLASH``）。本板配置未启用 Wi-Fi/TCP、UVC、H.264、RTSP、SD 卡、蓝牙和 ESP-NOW。

已在硬件上验证：全屏竖屏摄像头预览、扬声器静音、Windows 访问 ``ESP_FLASH`` 磁盘、预览运行期间 CDC REPL 可响应、实时画面颜色识别、LCD 使用后重新打开摄像头。尚未在硬件上验证：``sensor.QQVGA``（120x160）、个别设备的画面颠倒或镜像（见默认应用与调校）、BOOT 按键进入下载模式、``espdl`` 模型推理。

构建固件
--------------

使用 ESP-IDF v5.5.6 本地构建。先 source 其 ``export.sh``（Linux/macOS）或 ``export.ps1``（Windows），使 ``idf.py`` 进入 ``PATH``。在 Windows 上，还需安装 Visual Studio Build Tools 的“使用 C++ 的桌面开发”工作负载及 MSVC v143 组件，MicroPython 构建 ``mpy-cross`` 需要它们。

.. code-block:: bash

   idf.py --board UNIHIKER_K10 build
   idf.py --board UNIHIKER_K10 merge-bin

构建输出位于 ``build/UNIHIKER_K10/idf5.5/``。合并镜像为 ``merged-binary.bin``，应用镜像为 ``esp-vision.bin``。仓库根目录的 ``idf.py`` 扩展会校验固定的 ``lib/micropython`` 版本、生成干净的 MicroPython 构建副本、套用 ``overlay/micropython/``，并把 ``boards/UNIHIKER_K10/port/`` 投射进去。不要编辑 ``build/`` 下的生成文件。

文档检查
~~~~~~~~~~~~~~~~

中英文页面必须逐行保持平行。编辑文档后运行：

.. code-block:: bash

   python docs/gen_board_support.py
   python tools/ci/check_docs_format.py
   python tools/ci/check_docs_lang_sync.py
   python tools/ci/check_repository_hygiene.py

烧录开发板
---------------

1. 用 USB-C 数据线把 K10 连接到电脑。开发板枚举为 VID ``303A``、PID ``4003`` 的原生 USB 复合设备：CDC 串口用于主机传输/REPL，MSC 磁盘名为 ``ESP_FLASH``。在 Windows 上，CDC 功能显示为一个 COM 口，无需单独驱动。
2. 找到端口：Windows 上是 ``COMx``，Linux 上是 ``/dev/ttyACM0``，macOS 上是 ``/dev/cu.usbmodem*``。
3. 让运行中的固件移交 ROM 引导加载器。固件实现了 USB 复位协议，但 esptool 自身只对 PID ``0x1001`` 发送 USB-Serial/JTAG 复位序列，因此要传 ``--before usb_reset``：

.. code-block:: bash

   python -m esptool --chip esp32s3 --port <PORT> --before usb_reset --after no_reset chip_id

   开发板重启进入下载模式，应用端口消失，因此 esptool 在 ``Connecting...`` 后以串口错误结束，这是预期行为。ROM 会以 ``USB JTAG/serial debug unit``（VID ``303A``，PID ``1001``）的身份枚举到另一个端口。在 Windows 上，旧设备节点仍在列表中时新端口可能不出现：在管理员终端中用 ``pnputil /restart-device "USB\VID_303A&PID_4003\<serial>"`` 重启该节点，或在设备管理器中先禁用再启用，然后查找新端口。

4. 不再复位，把合并镜像以偏移 ``0x0`` 烧录到下载模式端口（esptool v5 的选项写作 ``usb-reset``/``no-reset``/``write-flash``）：

.. code-block:: bash

   python -m esptool --chip esp32s3 --port <ROM_PORT> --before no_reset --baud 460800 write_flash 0x0 merged-binary.bin

如果开发板是空板或移交未能进入下载模式，按住 BOOT 网络（GPIO0）拉低同时复位或上电，然后松开，再执行第二条命令（尚未在硬件上验证）。

若要烧录独立镜像，请使用 ``flasher_args.json`` 中的偏移：bootloader 在 ``0x0``，分区表在 ``0x8000``，应用在 ``0x10000``。切勿把 ``-app.bin`` 烧到 ``0x0``。

默认 ``/main.py`` 只在首次启动且文件缺失时写入。重新烧录固件不会覆盖已存在的 ``/main.py``。

在硬件上验证
------------------

烧录后，开发板复位并运行 ``/main.py``。正常启动表现为：

- 扬声器保持静音；没有巨大噪声或反复重启。
- USB CDC REPL 打印 ``ESP-VISION UNIHIKER K10 ready`` 并进入 ``>>>`` 提示符。

用以下脚本运行实时预览（Ctrl-C 停止）：

.. code-block:: python

   import display, sensor, time

   lcd = display.Display()
   sensor.reset()
   sensor.set_pixformat(sensor.RGB565)
   sensor.set_framesize(sensor.QVGA)
   sensor.skip_frames(time=1000)
   while True:
       img = sensor.snapshot()
       lcd.write(img, fit=True)
       img.flush()
       time.sleep_ms(20)

在原生竖屏窗口下，画面按 1:1 填满面板且方向正向（水平视场按面板的 3:4 比例裁剪）；红色物体显示为红色，蓝色物体显示为蓝色。

如果相关引脚可访问，ESP-IDF 启动日志会输出到 UART0（GPIO43 TX、GPIO44 RX，115200 8N1）。关键日志行包括：

.. code-block:: text

   k10_display: early init: reset reason=... internal free=... largest=... psram free=...
   k10_display: speaker amp held silent by I2S zero stream (... bytes preloaded)
   k10_display: expander ready: config=0x.. output=0x..
   k10_display: vendor ILI9341 init done, MADCTL=0x88
   esp_vision_camera: camera init: internal free=... largest=... dma largest=... psram free=...
   esp_vision_camera: camera init ok: ...
   esp_vision_camera: GC2145 window 480x640 at +560+280, output 240x320

显示核心把帧存储分配在 PSRAM（见显示），从而把内部 DMA 堆留给 GC2145 摄像头驱动。

在 REPL 中运行以下命令检查 Python 模块：

.. code-block:: python

   import sensor, display, image
   print(sensor.status())
   lcd = display.Display()
   print(lcd.width(), lcd.height())
   lcd.deinit()

二维码和 AprilTag 示例分别为 ``example/04-Barcodes/find_qrcodes.py`` 和 ``example/05-Feature-Detection/find_apriltags.py``。它们使用 ``sensor.snapshot()``、``img.find_qrcodes()`` 或 ``img.find_apriltags()`` 以及 ``img.flush()``，不依赖 LCD。

U 盘与模型传输
----------------------------

本板配置没有 SD 卡槽，模型和其他文件存放在片内 Flash 的 FAT 分区。USB 复合设备把该分区暴露为名为 ``ESP_FLASH`` 的大容量存储磁盘，CDC 同时承载主机传输和 REPL。固件把同一文件系统同时挂载在 ``/`` 和 ``/flash``，因此磁盘根目录就是 Python 的根目录。Windows 按 VID、PID 和接口编号绑定驱动：ESP32-S3 ROM USB-Serial-JTAG 的 PID 为 ``0x1001``，乐鑫 IDF 的 ``idf-driver`` 安装包会为 ``VID_303A&PID_1001&MI_02`` 安装 WinUSB 驱动（``USB JTAG debug unit``），该接口既是 ROM 的 JTAG 接口，也是本 CDC+MSC 复合设备的 MSC 接口，因此磁盘不会出现。开发板因此使用 PID ``0x4003`` 枚举。其他 CDC+MSC 板卡（如 ``ESP32_S3_EYE`` 和 ``AtomS3R-M12``）同样受此 Windows 驱动冲突影响，可能需要类似的 PID 调整。

1. 用 USB-C 数据线连接 K10，等待 Windows、macOS 或 Linux 枚举出 CDC 端口和 ``ESP_FLASH`` 卷。盘符或挂载路径由主机分配；该卷约有 9 MB 空间。
2. 把 ``.espdl`` 或 ``.tflite`` 文件复制到磁盘根目录。例如，把仓库中的 ``models/espdet/pico/face/espdet_pico_224_224_face.espdl`` 复制到该磁盘。
3. 在 Python 中使用 ``/flash/<file>``，例如 ``espdl.ESPDet("/flash/espdet_pico_224_224_face.espdl", score=0.5, nms=0.7)``。仓库示例使用 ``/sdcard/...`` 路径；在 K10 上请改为 ``/flash/...``。
4. 主机写入和 Python 写入要分开。磁盘挂载期间读取模型没有问题，但不要让主机和正在运行的 Python 脚本同时编辑同一文件。脚本需要写文件前，请停止主机端复制或安全弹出磁盘。
5. 如果未出现 ``ESP_FLASH`` 磁盘，在 REPL 中运行 ``import storage; print(storage.status("flash"))``。结果应显示 ``state='ready'`` 和 ``mounted=True``。在 Windows 上检查设备管理器：``UNIHIKER K10 Flash`` 接口必须使用 USB 大容量存储驱动，而不是 ``USB JTAG debug unit``（WinUSB）。如果固件升级后 Windows 仍保留旧的 ``USB JTAG debug unit`` 设备实例，请将其移除。

默认应用与调校
------------------------------

默认应用以 ``MAIN_PY`` 的形式保存在 ``boards/UNIHIKER_K10/board_inisetup.py`` 中，并冻结进固件。它让开发板保持空闲，以便主机工具接管。首次启动时，``py_inisetup.py`` 仅在 ``/main.py`` 不存在时将其写入 ``/main.py``。

- ``sensor.set_framesize(sensor.QVGA)`` 在本板选择 240x320（``ESP_VISION_K10_CAMERA_PORTRAIT=1``）；``sensor.QQVGA`` 选择 120x160（未在硬件上验证）。若设为 ``ESP_VISION_K10_CAMERA_PORTRAIT=0``，传感器改为输出标准的横向 320x240 和 160x120 画面。
- 原生竖屏窗口按 1:1 填满面板，因此 ``lcd.write(img, fit=True)`` 不需要任何旋转。如果个别设备画面上下颠倒或镜像，使用 ``sensor.set_hmirror()`` 和 ``sensor.set_vflip()``。
- ``img.flush()`` 向已连接的主机发布 JPEG 预览帧，没有主机订阅时会立即返回。
- Ctrl-C 能中断运行中的脚本，因为摄像头采集路径在每帧之前都会处理挂起的解释器事件；Ctrl-D 软复位并重新启动 ``/main.py``。
- 要修改默认应用，编辑 ``board_inisetup.py`` 后重新构建。快速实验可直接通过 REPL 编辑 ``/main.py``。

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

整帧通过一次 CASET/RASET/RAMWR 流发送。Panel IO 将 153600 字节的帧拆分为 32 KiB 的 SPI 事务并保持 CS 有效，然后通过 ``esp_lcd_panel_io_tx_param(io, -1, NULL, 0)`` 排空队列。显示核心把帧存储放在 PSRAM 并做 64 字节对齐，Panel IO 可以直接从 PSRAM 驱动 SPI DMA；这样内部 DMA 堆就留给了 GC2145 摄像头驱动。

扬声器功放
~~~~~~~~~~~~~~~~~

NS4168 的 ``CTRL`` 引脚接 3V3，因此没有软件关断。仅将 I2S 引脚拉低并不够：始终使能的功放会放大浮空引脚噪声，产生很大声响。固件改为在 I2S1 上持续输出有效的 Philips I2S 零数据帧（16 kHz、立体声、16 位、``auto_clear=true``、4 个 240 帧的 DMA 描述符、预加载 4096 字节零数据），并在 ``app_main()`` 最开始的 ``esp_vision_board_early_init()`` 中启动，早于 MicroPython、USB、背光和摄像头。如果 I2S 初始化失败，则将引脚拉低作为回退。不要移除或推迟这一早期初始化。

摄像头
~~~~~~

GC2145 以 RGB565 格式把原生 240x320 竖屏窗口（QVGA）输出到 PSRAM。板级后端使用与 esp32-camera GC2145 驱动 ``set_framesize()``（抽样模式）相同的寄存器算法设置裁剪窗口：240x320 使用居中的 480x640 窗口二分抽样，120x160 的 QQVGA 使用 360x480 窗口三分抽样。像素数与横向帧尺寸相同，因此 esp32-camera 的 DMA 缓冲保持不变，只是重新标注上报的宽高。其 XCLK 运行在 15 MHz，因为传感器 PLL 在 10 MHz 下无法锁定。SCCB 复用使用旧版驱动安装的板级 I2C0 总线，传感器复位由扩展器 P01 驱动。摄像头输出为大端 RGB565，会被字节交换为原生小端格式（``ESP_VISION_K10_CAMERA_SWAP_RGB565=1``）。

启动诊断
~~~~~~~~~~~~~~~~

``esp_vision_board_early_init()`` 在 ``app_main()`` 开始时记录复位原因以及内部/PSRAM 堆信息。摄像头后端在 ``esp_camera_init()`` 前后记录堆信息。

故障排查
---------------

.. list-table::
   :header-rows: 1
   :widths: 32 68

   * - 现象
     - 检查
   * - 背光不亮且没有 ``k10_display`` 日志行
     - 确认合并镜像烧录在 ``0x0``；检查 ``k10_display: expander ready`` 和 ``vendor ILI9341 init done`` 日志；验证 GPIO47/48 上的 I2C，并确认没有加入无效的扩展器寄存器写入。
   * - 显示正常，摄像头预览失败
     - 阅读 ``esp_vision_camera`` 日志。确认帧存储在 PSRAM，摄像头有内部 DMA 内存可用，并确认 GC2145 XCLK 为 15 MHz。
   * - 巨大噪声、反复重启或 brownout
     - I2S 零数据流未运行。检查日志中是否有 ``speaker amp held silent by I2S zero stream``，并确认 ``esp_vision_board_early_init()`` 在其他初始化之前被调用。
   * - 红色和蓝色互换
     - 检查面板的 ``ESP_VISION_LCD_BGR_ORDER`` 和 MADCTL ``0x88``，以及摄像头的 ``ESP_VISION_K10_CAMERA_SWAP_RGB565``。
   * - 画面上下颠倒或镜像
     - 使用 ``sensor.set_hmirror()`` 和 ``sensor.set_vflip()``。
   * - ``display.Display()`` 抛出异常
     - 检查扩展器日志和 I2C 接线。厂商的 ``0x2A`` 扩展器写入会被 XL9535 拒绝，不得重新加入。
   * - 烧录后仍运行旧应用
     - ``/main.py`` 已存在。擦除 Flash 后重新烧录，或通过 REPL 删除 ``/main.py``。
   * - 没有出现 USB 端口
     - 使用 USB-C 数据线，而不是仅充电线。Windows 上查找 VID ``303A`` 和 PID ``4003``。如果开发板处于下载模式，会枚举为 ``USB JTAG/serial debug unit`` 并使用另一个端口；如果 Windows 仍列出旧端口而没有新端口，请重启旧设备节点（见“烧录开发板”）。
   * - 没有出现 ``ESP_FLASH`` 磁盘
     - Flash 分区未挂载、主机未分配盘符，或 Windows 为大容量存储接口绑定了 ``USB JTAG debug unit``（WinUSB）（见“U 盘与模型传输”）。检查 ``storage.status("flash")``，在设备管理器中确认 VID ``303A``/PID ``4003``，并在磁盘管理中分配盘符。

板卡文件
-----------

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
   * - ``platform/main.c``
     - 在 ``app_main()`` 开始时调用的弱符号 ``esp_vision_board_early_init()`` 钩子。
   * - ``overlay/micropython/ports/esp32/esp32_common.cmake``
     - 将 ``esp_driver_i2s`` 加入 ESP-IDF 组件。
   * - ``docs/en/how-to/unihiker-k10.rst``、``docs/zh_CN/how-to/unihiker-k10.rst``
     - 本指南的英文和中文版本。
   * - ``docs/board_model.py``
     - 生成的开发板支持表使用的板级图片和能力元数据。
