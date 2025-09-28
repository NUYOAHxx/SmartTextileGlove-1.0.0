# SmartTextileGlove 固件程序说明文档

## 文档概述

本项目针对智能纺织手套（Smart Textile Glove）开发的多通道传感器数据采集固件，主要基于Nordic nRF52系列芯片（如nRF52832），使用SAADC（模数转换器）测量纺织传感器电阻值（基于分压电路模型）。固件支持有线和无线传输，适用于开发调试、生产部署和数据接收场景。

项目包含四个核心固件变体：

- **wired_adc_code**：有线采集固件（24通道）。
- **wireless_rx_adc_code**：无线接收固件（BLE Peripheral）。
- **wireless_tx_adc_code_devkit**：无线发送固件（开发套件版，24通道）。
- **wireless_tx_adc_code_custompcb**：无线发送固件（自定义PCB版，32通道）。

此外，bno055_driver提供辅助传感器驱动（BNO055 IMU），可集成到固件中；Python Scripts目录下的工具（如32ChResistanceGrapher.py）用于数据可视化和日志记录，非固件核心。

**关键技术栈**：

- SDK：Nordic nRF5 SDK v16（或兼容版本）。
- 外围：BLE Nordic UART Service (NUS) 用于无线传输。
- 硬件：nRF52开发板或自定义PCB，外部MUX（8选1多路复用器，如ADG758）和运放电路（增益GAIN、偏置R_BIAS/V_BIAS）。
- 采样：12位SAADC，定时器+PPI硬件触发，平均3次采样/通道。

**注意事项**：

- 所有固件强调低功耗和实时性，但无线版本需注意BLE连接稳定性（MTU大小、包分片）。
- 电路参数（R_BIAS、V_BIAS、GAIN）因硬件而异，修改需重新校准电阻计算公式。
- 潜在风险：BLE分包重组可能丢失数据；自定义PCB需验证GPIO引脚映射（PIN_MUX_A/B/C/EN）。

## 固件变体详细说明

### 1. wired_adc_code（有线采集固件）

#### 描述

这是一个纯有线版本的传感器数据采集程序，位于 `Firmware\wired_adc_code\examples\peripheral\ReadoutV2\main.c`。程序通过GPIO控制MUX切换8个通道，使用3个ADC通道（AIN4-AIN6）采集模拟信号，每通道平均3次采样，将ADC读数转换为电压和电阻值（公式：R_sensor = (R_BIAS * V_out / GAIN) / (V_BIAS - V_out / GAIN)），然后通过UART输出逗号分隔的电阻值（总24通道）。采样间隔2ms，由定时器驱动，无BLE功能。适合本地测试或连接PC的场景。

#### 与其他固件的区别

- 传输：UART有线输出 vs. 无线BLE。
- 通道：24通道（3 ADC × 8 MUX） vs. 自定义PCB的32通道。
- 复杂度：最简单，无连接管理，但不支持无线部署。

#### 硬件要求

- 芯片：nRF52832（或兼容nRF52）。
- 外围：8选1 MUX（引脚：A=11, B=12, C=13, EN=14）；运放电路（R_BIAS=1355Ω, V_BIAS=1.25V, GAIN=8.925）；传感器连接到AIN4-AIN6。
- 开发板：nRF52 DK（开发套件），UART连接PC（RX/TX引脚）。

#### 软件要求

- IDE：Nordic nRF5 SDK v16 + SEGGER Embedded Studio（或Keil/VS Code with nRF Connect）。
- 依赖：nRF5 SDK components（boards, drivers_nrf, libraries等），无需BLE SoftDevice。
- 配置：编辑 `sdk_config.h`启用SAADC、TIMER、UART（波特率1Mbps）。

#### 编译与烧录步骤

1. 打开SEGGER Embedded Studio，导入项目 `sdk_config.h`和 `main.c`。
2. 配置目标：nRF52832_xxAA（或自定义）。
3. 构建：Build > Build Solution（确保无错误，检查linter如nrf_log）。
4. 烧录：使用nRF Connect for Desktop（Programmer工具）连接DK，加载.hex文件到芯片。启用UART输出（波特率115200或1M）。
5. 验证：连接PC串口工具（如PuTTY），观察输出如“123.4,567.8,...\r\n”。

#### 用法指南

- **运行**：上电后，程序自动启动采样，每完成24通道扫描+平均后输出一行电阻数据（格式：ch1,ch2,...,ch24\r\n）。采样率约每秒50帧（取决于定时器）。
- **调试**：通过UART监控原始ADC值（修改main.c添加printf）。调整AVG_NUM_SAMPLES增加精度，但会降低帧率。
- **集成**：连接PC运行Python Scripts（如ResistanceGrapherAndLogger.py）读取UART数据进行绘图/日志。
- **常见问题**：如果无输出，检查MUX引脚电平和VREF（3.6V）。不支持无线，适用于原型验证。

### 2. wireless_rx_adc_code（无线接收固件）

#### 描述

这是一个BLE外围设备固件，位于 `Firmware\wireless_rx_adc_code\examples\ble_peripheral\ble_app_uart\main.c`，用于接收发送端的分片数据包并重组输出到UART。程序不采集数据，而是监听BLE连接，通过NUS服务接收以'?'开头（起始+总包数）、':'（中间包）、'!'（结束）标记的包，验证序号后拼接完整字符串（电阻数据），然后通过UART转发。支持连接参数优化（间隔7.5-10ms，监督超时4s）。

#### 与其他固件的区别

- 角色：接收器（Peripheral） vs. 发送器（Central）。
- 功能：数据重组+UART输出 vs. ADC采集+打包发送。
- 通道：通用，支持24/32通道数据，无本地采样。

#### 硬件要求

- 芯片：nRF52832。
- 外围：UART连接PC/主机（1Mbps波特率）；可选LED指示连接状态。
- 开发板：nRF52 DK，作为接收端。

#### 软件要求

- IDE：nRF5 SDK v16 + SEGGER。
- 依赖：BLE SoftDevice S132，NUS服务组件。
- 配置：`sdk_config.h`启用BLE、NUS、UART；设置DEVICE_NAME="Nordic_UART"。

#### 编译与烧录步骤

1. 导入项目到SEGGER，配置nRF52832 + S132 SoftDevice。
2. 构建：启用BLE广告（间隔40ms，超时180s）。
3. 烧录：nRF Connect加载.hex + SoftDevice，确保BLE使能。
4. 验证：使用nRF Connect App扫描设备，连接后发送测试数据观察UART输出。

#### 用法指南

- **运行**：上电后自动广播（LED闪烁），发送端连接后接收数据，重组后输出完整行到UART（如“123.4,567.8,...\r\n”）。
- **调试**：监控BLE日志（nrf_log），检查包序号错误（printf "ERROR: Invalid packet"）。调整MIN/MAX_CONN_INTERVAL优化延迟。
- **集成**：PC运行Python工具连接UART，接收重组数据。支持多设备广播，但单连接。
- **常见问题**：如果重组失败，检查包大小（MAX_DATA_LEN=20字节）和MTU（默认23字节）。适用于数据中继场景。

### 3. wireless_tx_adc_code_devkit（无线发送固件 - 开发套件版）

#### 描述

位于 `Firmware\wireless_tx_adc_code_devkit\examples\ble_central\ble_app_uart_c\main.c`，作为BLE中央设备，扫描并连接接收端，同时采集24通道传感器数据（3 ADC × 8 MUX，电路参数同有线版）。平均3次采样后计算电阻，格式化为字符串，分成20字节包（头部2字节）通过NUS发送（间隔6ms）。连接建立后启动采样，支持自动重连。

#### 与其他固件的区别

- 硬件：开发套件优化（引脚默认） vs. 自定义PCB的32通道+不同电路。
- 采样：6ms间隔 vs. 自定义的2ms（更高帧率）。
- 角色：Central扫描连接 vs. Peripheral被动接收。

#### 硬件要求

- 芯片：nRF52832（DK版）。
- 外围：同有线版MUX和传感器；BLE天线。
- 开发板：nRF52 DK，确保AIN4-6和GPIO 11-14可用。

#### 软件要求

- IDE：nRF5 SDK v16 + SEGGER。
- 依赖：BLE S132，NUS客户端，SAADC/TIMER/PPI。
- 配置：`sdk_config.h`启用Central模式、扫描参数（间隔100ms，窗口50ms）。

#### 编译与烧录步骤

1. 导入项目，配置nRF52832 + S132。
2. 构建：检查BLE扫描和NUS客户端。
3. 烧录：nRF Connect加载.hex，确保SoftDevice版本匹配。
4. 验证：运行后扫描接收端，连接成功后观察BLE日志和UART调试输出。

#### 用法指南

- **运行**：上电启动扫描（LED指示），连接接收端后自动采集/发送，每帧数据分包传输。帧率约160Hz（6ms间隔）。
- **调试**：添加printf监控电阻值；调整SCAN_INTERVAL优化连接时间。
- **集成**：与接收固件配对，使用Python工具记录无线数据。支持UART回显（ECHOBACK_BLE_UART_DATA=0禁用）。
- **常见问题**：连接超时检查广告UUID（NUS_SERVICE）；数据丢失调整MTU（gatt_init中设置NRF_SDH_BLE_GATT_MAX_MTU_SIZE）。

### 4. wireless_tx_adc_code_custompcb（无线发送固件 - 自定义PCB版）

#### 描述

位于 `Firmware\wireless_tx_adc_code_custompcb\examples\ble_central\ble_app_uart_c\main.c`，类似devkit版，但适配自定义PCB：4 ADC通道（总32通道），电路参数R_BIAS=9100Ω、V_BIAS=1.202V、GAIN=15，采样间隔2ms。其他功能相同：Central扫描、NUS分包发送、平均3次采样。缓冲区增大以支持更多通道。

#### 与其他固件的区别

- 通道/参数：32通道 + 调整电路 vs. devkit的24通道。
- 性能：2ms间隔（更高实时性） vs. devkit的6ms。
- 硬件：自定义PCB（可能优化功耗/尺寸） vs. 标准DK。

#### 硬件要求

- 芯片：nRF52832（自定义板）。
- 外围：4通道ADC输入（AIN4-7），MUX和运放（R_BIAS=9100Ω等）；验证GPIO映射。
- 开发板：自定义PCB，确保电源稳定（3.3V）和BLE模块。

#### 软件要求

- IDE：同devkit，但检查 `sdk_config.h`通道数（NUM_ADC_CHANS=4）。
- 依赖：同devkit，增加缓冲区大小（sensResBuf[32]）。
- 配置：更新MUX_LAST_CHANNEL=31，电路常量。

#### 编译与烧录步骤

1. 导入项目，修改NUM_ADC_CHANS=4和电路参数。
2. 构建：验证32通道缓冲区无溢出。
3. 烧录：使用J-Link或nRF Connect SWD接口加载到自定义板。
4. 验证：连接示波器检查采样波形，BLE App测试连接。

#### 用法指南

- **运行**：类似devkit，扫描连接后高帧率（500Hz）发送32通道数据。UART输出用于本地调试。
- **调试**：监控sensResBuf溢出；调整GAIN校准电阻精度。
- **集成**：配对32通道接收端，Python工具如32ChResistanceGrapher.py处理数据。支持机器学习扩展（见PythonGrapher\32ChGrapherMachineLearning.py）。
- **常见问题**：PCB噪声高时增加滤波；通道数多导致BLE负载增，优化numMsgChunks分包。

## 通用用法与注意

- **编译环境**：安装nRF5 SDK v16，SEGGER Embedded Studio。克隆项目后运行 `make`或IDE构建。
- **烧录工具**：nRF Connect for Desktop（免费用），或J-Link Commander。
- **测试流程**：1) 烧录发送/接收固件；2) 用nRF Connect App验证BLE；3) 运行Python脚本（如24Ch/32ChResistanceGrapher.py）连接UART/BLE采集数据；4) 观察电阻变化（弯曲手套传感器）。
- **性能优化**：无线帧率受BLE间隔影响（<10ms低延迟）；平均采样平衡精度/速度。
- **扩展**：集成bno055_driver添加IMU数据（修改main.c调用bno055.c）；Python工具支持日志、阈值过滤、ML分类。
- **故障排除**：无数据检查电源/VREF；BLE断连调整监督超时；linter错误修复导入（nrf_log.h等）。

此文档基于当前代码分析，如需更新（e.g., 新版本SDK），请提供反馈。

*文档创建日期：2025-09-28*
*版本：1.0*



[MODE: PLAN]

Thinking Process: Hmm... [Systems Thinking: 基于先前SDK编辑指导，规划编译-烧录的全链路，确保从SES导入到nRF Connect验证，覆盖Windows环境和Reader32Ch v2 PCB的SWD连接。Critical Thinking: 突出潜在失败点如SoftDevice地址偏移（0x26000）和J-Link权限，建议逐步测试（先无传感器编译，再带硬件烧录），以最小风险确认32通道功能。]

以下是针对您的项目（`wireless_tx_adc_code_custompcb`，自定义32通道PCB版）的完整编译和烧录指南。假设您已手动编辑 `sdk_config.h`（如SAADC_ENABLED=1, RESOLUTION=2），并准备好Reader32Ch v2硬件（SWD接口可用）。整个过程用免费工具，Windows 10兼容（您的OS）。如果已安装环境，直接跳到步骤2。

参考Firmware_Guide.md的“编译与烧录步骤”——这里更详细，包含截图式指导和故障排除。总时长：首次30min，后续5min。

### 1. 环境准备（如果未安装，约10-15min）

确保工具链就绪，避免"tool not found"错误。

- **硬件准备**：

  - PCB：Reader32Ch v2上电3.3V（USB或电池），传感器可选先不连（测试基本功能）。
  - 连接：J-Link探针（或nRF52 DK onboard J-Link）到PCB SWD引脚：
    - SWDIO → P0.25 (或PCB SWD头pin2)
    - SWCLK → P0.27 (pin4)
    - RESET → RESET (pin6)
    - VDD → 3.3V (pin1, GND pin3)
    - USB连PC（J-Link驱动自动安装，设备管理器检查"J-Link"无黄叹号）。
  - 如果无J-Link：用廉价ST-Link v2适配SWD（需OpenOCD配置），或借nRF52 DK。
- **软件安装**：

  1. **nRF5 SDK v16**（基础库）：

     - 下载：https://www.nordicsemi.com/Products/Development-software/nRF5-SDK/Download （v16.0.0, ~500MB）。
     - 解压到 `D:\nRF5_SDK_16.0.0`（避免中文路径）。
     - 确认项目链接：您的Codes/Firmware下有components/（从SDK复制？如果无，复制SDK的components到项目）。
  2. **SEGGER Embedded Studio (SES) v7**（编译IDE）：

     - 下载：https://www.segger.com/downloads/embedded-studio/nordic/ （免费nRF包）。
     - 安装：运行.exe，默认路径。
     - 配置：启动SES > Edit > Preferences > Code Relocation > Set SDK路径到 `D:\nRF5_SDK_16.0.0`。
     - nRF包：Tools > Package Manager > Install "nRF5 Support"（自动导入SDK示例）。
  3. **nRF Connect for Desktop v3.0+**（烧录/调试）：

     - 下载：https://www.nordicsemi.com/Products/Development-tools/nRF-Connect-for-desktop/Download 。
     - 安装：选"Programmer"（烧录）和"Flash Programmer"（备选）。
     - J-Link驱动：nRF Connect > Help > Device Manager > Install（或SEGGER官网下载J-Link Software）。
  4. **SoftDevice S132 v6.1.1**（BLE栈，必须）：

     - 下载：https://www.nordicsemi.com/Products/Development-software/nRF5-SDK/Download （SDK内有，或单独https://developer.nordicsemi.com/nRF_Connect_SDK/doc/2.0.0/nrf/lib/s132.html）。
     - 解压：S132_nrf52_6.1.1_softdevice.hex 到项目根（地址0x00000）。
- **项目检查**：

  - 路径：`D:\BaiduNetdiskDownload\Project\SmartTextileGlove-1.0.0\Codes\Firmware\Firmware\wireless_tx_adc_code_custompcb`。
  - 确认文件：main.c (1245行), sdk_config.h (8735行, 已改SAADC=1), components/ (驱动)。
  - 如果项目无.sln：SES会自动检测makefile。

### 2. 编译（Generate .hex，约2-5min）

用SES构建项目，生成应用.hex。

1. **打开SES并导入项目**：

   - 启动SEGGER Embedded Studio。
   - File > Open nRF5 Solution > 导航到 `wireless_tx_adc_code_custompcb` > 选 `ses`文件夹下的.sln文件（如果无：File > Import > Makefile Project > 选项目根makefile）。
   - 项目加载：看到"ble_app_uart_c"目标，Device=nRF52832_xxAA。
2. **配置项目选项**（确保兼容您的编辑）：

   - 右键项目 > Options：
     - General Options > Target > Device = nRF52832_xxAA。
     - Code > Optimization = -O2 (Release) 或 -Og (Debug)。
     - Preprocessor > Include Paths > 添加SDK路径 `D:\nRF5_SDK_16.0.0\components`。
     - Linker > Memory Map > Flash Size=256kB, RAM=64kB。
     - Debugger > Driver Setup > J-Link > DLL= JLinkARM.dll, Speed=Auto。
   - 如果sdk_config.h变更：Project > Clean > Clean Solution（清除缓存）。
3. **构建项目**：

   - Build > Build Solution (或Ctrl+Shift+B / F7)。
   - 输出窗口（底部）：监控进度，预期：
     ```
     Compiling 'main.c'...
     Linking...
     Build succeeded. 0 Error(s), 0 Warning(s).
     ```
   - 生成文件：`_build\nrf52832_xxaa.hex` 和 .out（在examples/ble_central/ble_app_uart_c/下，~50-100KB）。
   - 时间：首次索引SDK~2min，后续<10s。
4. **故障排除**：

   - **"sdk_config.h not found"**：Project > Add > Existing Files > 添加config/sdk_config.h。
   - **"undefined reference to nrf_drv_saadc_init"**：确认NRF_DRV_SAADC_ENABLED=1，重新Clean+Build。
   - **Flash溢出 (>256KB)**：减小日志（NRF_LOG_ENABLED=0）或优化代码（main.c移除printf）。
   - **Include错误**：确认components路径，复制SDK的boards/pca10056.h（DK板定义，如果用自定义板改成pca10100）。
   - 成功标志：.hex文件存在，大小合理（~40KB）。

### 3. 烧录（Flash到PCB，约1-3min）

用nRF Connect Programmer烧SoftDevice + 应用。

1. **启动nRF Connect Programmer**：

   - 打开nRF Connect > Programmer app（桌面图标）。
   - 左侧"Select Device" > 检测J-Link/PCB > 点击Connect（显示"Connected to nRF52832"）。
   - 如果"Disconnected"：检查SWD线（短? 电源?），试"Recover"（全擦除）或重插USB。
2. **擦除芯片（可选，清旧固件）**：

   - 工具栏 > Erase All（全擦Flash/RAM，~5s）。
   - 确认：Device Info > Flash=256KB可用。
3. **烧录SoftDevice S132**（先烧BLE栈，地址0x00000）：

   - 点击"Add File" > 选S132_nrf52_6.1.1_softdevice.hex。
   - 设置地址：0x00000（默认）。
   - 点击"Write"（~10s，进度条）。
   - 验证：点击"Read" > Compare（匹配原hex）。
4. **烧录应用.hex**（地址0x26000，SoftDevice后）：

   - Add File > 选_build\nrf52832_xxaa.hex。
   - 地址：0x26000（计算：SoftDevice大小~152KB=0x26000）。
   - Write（~5s）。选项：Do Not Erase（保留SoftDevice），Verify=On。
   - 如果有merged.hex（用mergehex工具预合并）：直接烧地址0x00000。
5. **完成与重置**：

   - 点击"Reset"（复位芯片）。
   - Disconnect，拔线/上电PCB。
   - 命令行备选（nrfjprog，nRF Connect安装）：
     ```
     nrfjprog --eraseall -f NRF52  // 全擦
     nrfjprog --program S132_nrf52_6.1.1_softdevice.hex --sectorerase -f NRF52
     nrfjprog --program _build\nrf52832_xxaa.hex --sectorerase --reset -f NRF52
     ```
6. **故障排除**：

   - **"Cannot connect"**：J-Link驱动问题（重装SEGGER J-Link），或PCB SWD短路（多用表测）。试nrfjprog --recover。
   - **"Write failed (NVMC)"**：芯片保护，擦除UICR（nrfjprog --eraseuicr）。
   - **地址错**：SoftDevice hex大小用hex编辑器查（~0x26000），或用nRF Connect自动检测。
   - **Windows权限**：以管理员运行nRF Connect/J-Link Commander。

### 4. 验证与测试（确认运行，约5min）

烧录后测试固件在PCB上工作。

1. **基本启动**：

   - 上电PCB（3.3V），连接PC UART（PuTTY/Tera Term, COMx从设备管理器, 1Mbps, 8N1）。
   - 预期输出："UART Start!\r\n" 和 "BLE UART central example started."（如果日志启用，更多"SAADC: Init"）。
   - 无输出：检查波特率（试115200），或RTT（SEGGER RTT Viewer连J-Link查看nrf_log）。
2. **BLE功能**：

   - 用nRF Connect Mobile（Android/iOS）或PC版扫描：找"nRF52"或自定义名，连接（UUID: NUS）。
   - 成功：日志"Connected to target"，LED闪烁（如果PCB有）。
   - 测试发送：App发送字符串，PCB UART回显（如果ECHOBACK=1）。
3. **采样功能（32通道）**：

   - 连传感器（FPC到PCB 32针接口，从BOM_Readout32ch.csv查连接器）。
   - 弯曲手套/电阻：UART输出一行32值，如"123.4,567.8,...,999.9\r\n"（Ω，变化0-100k）。
   - 帧率：~500Hz（2ms），用Python 32ChResistanceGrapher.py连UART记录/绘图。
   - 无数据：检查MUX（GPIO11-14，示波器看切换），V_BIAS=1.202V（多用表），或main.c添加printf(adcReading)调试saadc_callback。
4. **无线集成**：

   - 烧录接收固件（wireless_rx_adc_code）到另一板/App。
   - PCB作为Central连接：观察接收端UART完整数据（无"ERROR: Invalid packet"）。
   - 性能：MTU=247下，分包少（~2-3包/帧），延迟<20ms。
5. **高级验证**：

   - RTT调试：J-Link连，SES > Debug > Start（断点main.c第994行）。
   - 功耗：用功率计测~5mA（采样+BLE），优化nrf_pwr_mgmt_run()。
   - PCB特定：从Reader32chv2.PDF查AIN4-7噪声（<1mV），Drill Files.zip确认层叠无EMI。

### 提示

- **全流程脚本**：用批处理.bat自动化（nrfjprog命令），或VS Code nRF扩展一键Build+Flash。
- **常见坑**：SoftDevice版本错（用S132 v6.1.1匹配SDK16）；路径有中文（改英文）；防火墙挡J-Link。
- **资源**：Nordic教程 https://infocenter.nordicsemi.com ，或DevZone论坛搜索"SES build nRF52832"。
- **更新文档**：Firmware_Guide.md可添加这些步骤，如果需要我编辑文件。

编译烧录成功后，您的PCB就能无线采集手套数据！如果报错（如"Build failed: ...saadc"），分享输出我诊断。下一步跑Python测试？


[MODE: PLAN]

Thinking Process: Hmm... [Systems Thinking: 基于先前SDK编辑指导，规划编译-烧录的全链路，确保从SES导入到nRF Connect验证，覆盖Windows环境和Reader32Ch v2 PCB的SWD连接。Critical Thinking: 突出潜在失败点如SoftDevice地址偏移（0x26000）和J-Link权限，建议逐步测试（先无传感器编译，再带硬件烧录），以最小风险确认32通道功能。]

以下是针对您的项目（`wireless_tx_adc_code_custompcb`，自定义32通道PCB版）的完整编译和烧录指南。假设您已手动编辑`sdk_config.h`（如SAADC_ENABLED=1, RESOLUTION=2），并准备好Reader32Ch v2硬件（SWD接口可用）。整个过程用免费工具，Windows 10兼容（您的OS）。如果已安装环境，直接跳到步骤2。

参考Firmware_Guide.md的“编译与烧录步骤”——这里更详细，包含截图式指导和故障排除。总时长：首次30min，后续5min。

### 1. 环境准备（如果未安装，约10-15min）
确保工具链就绪，避免"tool not found"错误。

- **硬件准备**：
  - PCB：Reader32Ch v2上电3.3V（USB或电池），传感器可选先不连（测试基本功能）。
  - 连接：J-Link探针（或nRF52 DK onboard J-Link）到PCB SWD引脚：
    - SWDIO → P0.25 (或PCB SWD头pin2)
    - SWCLK → P0.27 (pin4)
    - RESET → RESET (pin6)
    - VDD → 3.3V (pin1, GND pin3)
    - USB连PC（J-Link驱动自动安装，设备管理器检查"J-Link"无黄叹号）。
  - 如果无J-Link：用廉价ST-Link v2适配SWD（需OpenOCD配置），或借nRF52 DK。

- **软件安装**：
  1. **nRF5 SDK v16**（基础库）：
     - 下载：https://www.nordicsemi.com/Products/Development-software/nRF5-SDK/Download （v16.0.0, ~500MB）。
     - 解压到`D:\nRF5_SDK_16.0.0`（避免中文路径）。
     - 确认项目链接：您的Codes/Firmware下有components/（从SDK复制？如果无，复制SDK的components到项目）。

  2. **SEGGER Embedded Studio (SES) v7**（编译IDE）：
     - 下载：https://www.segger.com/downloads/embedded-studio/nordic/ （免费nRF包）。
     - 安装：运行.exe，默认路径。
     - 配置：启动SES > Edit > Preferences > Code Relocation > Set SDK路径到`D:\nRF5_SDK_16.0.0`。
     - nRF包：Tools > Package Manager > Install "nRF5 Support"（自动导入SDK示例）。

  3. **nRF Connect for Desktop v3.0+**（烧录/调试）：
     - 下载：https://www.nordicsemi.com/Products/Development-tools/nRF-Connect-for-desktop/Download 。
     - 安装：选"Programmer"（烧录）和"Flash Programmer"（备选）。
     - J-Link驱动：nRF Connect > Help > Device Manager > Install（或SEGGER官网下载J-Link Software）。

  4. **SoftDevice S132 v6.1.1**（BLE栈，必须）：
     - 下载：https://www.nordicsemi.com/Products/Development-software/nRF5-SDK/Download （SDK内有，或单独https://developer.nordicsemi.com/nRF_Connect_SDK/doc/2.0.0/nrf/lib/s132.html）。
     - 解压：S132_nrf52_6.1.1_softdevice.hex 到项目根（地址0x00000）。

- **项目检查**：
  - 路径：`D:\BaiduNetdiskDownload\Project\SmartTextileGlove-1.0.0\Codes\Firmware\Firmware\wireless_tx_adc_code_custompcb`。
  - 确认文件：main.c (1245行), sdk_config.h (8735行, 已改SAADC=1), components/ (驱动)。
  - 如果项目无.sln：SES会自动检测makefile。

### 2. 编译（Generate .hex，约2-5min）
用SES构建项目，生成应用.hex。

1. **打开SES并导入项目**：
   - 启动SEGGER Embedded Studio。
   - File > Open nRF5 Solution > 导航到`wireless_tx_adc_code_custompcb` > 选`ses`文件夹下的.sln文件（如果无：File > Import > Makefile Project > 选项目根makefile）。
   - 项目加载：看到"ble_app_uart_c"目标，Device=nRF52832_xxAA。

2. **配置项目选项**（确保兼容您的编辑）：
   - 右键项目 > Options：
     - General Options > Target > Device = nRF52832_xxAA。
     - Code > Optimization = -O2 (Release) 或 -Og (Debug)。
     - Preprocessor > Include Paths > 添加SDK路径`D:\nRF5_SDK_16.0.0\components`。
     - Linker > Memory Map > Flash Size=256kB, RAM=64kB。
     - Debugger > Driver Setup > J-Link > DLL= JLinkARM.dll, Speed=Auto。
   - 如果sdk_config.h变更：Project > Clean > Clean Solution（清除缓存）。

3. **构建项目**：
   - Build > Build Solution (或Ctrl+Shift+B / F7)。
   - 输出窗口（底部）：监控进度，预期：
     ```
     Compiling 'main.c'...
     Linking...
     Build succeeded. 0 Error(s), 0 Warning(s).
     ```
   - 生成文件：`_build\nrf52832_xxaa.hex` 和 .out（在examples/ble_central/ble_app_uart_c/下，~50-100KB）。
   - 时间：首次索引SDK~2min，后续<10s。

4. **故障排除**：
   - **"sdk_config.h not found"**：Project > Add > Existing Files > 添加config/sdk_config.h。
   - **"undefined reference to nrf_drv_saadc_init"**：确认NRF_DRV_SAADC_ENABLED=1，重新Clean+Build。
   - **Flash溢出 (>256KB)**：减小日志（NRF_LOG_ENABLED=0）或优化代码（main.c移除printf）。
   - **Include错误**：确认components路径，复制SDK的boards/pca10056.h（DK板定义，如果用自定义板改成pca10100）。
   - 成功标志：.hex文件存在，大小合理（~40KB）。

### 3. 烧录（Flash到PCB，约1-3min）
用nRF Connect Programmer烧SoftDevice + 应用。

1. **启动nRF Connect Programmer**：
   - 打开nRF Connect > Programmer app（桌面图标）。
   - 左侧"Select Device" > 检测J-Link/PCB > 点击Connect（显示"Connected to nRF52832"）。
   - 如果"Disconnected"：检查SWD线（短? 电源?），试"Recover"（全擦除）或重插USB。

2. **擦除芯片（可选，清旧固件）**：
   - 工具栏 > Erase All（全擦Flash/RAM，~5s）。
   - 确认：Device Info > Flash=256KB可用。

3. **烧录SoftDevice S132**（先烧BLE栈，地址0x00000）：
   - 点击"Add File" > 选S132_nrf52_6.1.1_softdevice.hex。
   - 设置地址：0x00000（默认）。
   - 点击"Write"（~10s，进度条）。
   - 验证：点击"Read" > Compare（匹配原hex）。

4. **烧录应用.hex**（地址0x26000，SoftDevice后）：
   - Add File > 选_build\nrf52832_xxaa.hex。
   - 地址：0x26000（计算：SoftDevice大小~152KB=0x26000）。
   - Write（~5s）。选项：Do Not Erase（保留SoftDevice），Verify=On。
   - 如果有merged.hex（用mergehex工具预合并）：直接烧地址0x00000。

5. **完成与重置**：
   - 点击"Reset"（复位芯片）。
   - Disconnect，拔线/上电PCB。
   - 命令行备选（nrfjprog，nRF Connect安装）：
     ```
     nrfjprog --eraseall -f NRF52  // 全擦
     nrfjprog --program S132_nrf52_6.1.1_softdevice.hex --sectorerase -f NRF52
     nrfjprog --program _build\nrf52832_xxaa.hex --sectorerase --reset -f NRF52
     ```

6. **故障排除**：
   - **"Cannot connect"**：J-Link驱动问题（重装SEGGER J-Link），或PCB SWD短路（多用表测）。试nrfjprog --recover。
   - **"Write failed (NVMC)"**：芯片保护，擦除UICR（nrfjprog --eraseuicr）。
   - **地址错**：SoftDevice hex大小用hex编辑器查（~0x26000），或用nRF Connect自动检测。
   - **Windows权限**：以管理员运行nRF Connect/J-Link Commander。

### 4. 验证与测试（确认运行，约5min）
烧录后测试固件在PCB上工作。

1. **基本启动**：
   - 上电PCB（3.3V），连接PC UART（PuTTY/Tera Term, COMx从设备管理器, 1Mbps, 8N1）。
   - 预期输出："UART Start!\r\n" 和 "BLE UART central example started."（如果日志启用，更多"SAADC: Init"）。
   - 无输出：检查波特率（试115200），或RTT（SEGGER RTT Viewer连J-Link查看nrf_log）。

2. **BLE功能**：
   - 用nRF Connect Mobile（Android/iOS）或PC版扫描：找"nRF52"或自定义名，连接（UUID: NUS）。
   - 成功：日志"Connected to target"，LED闪烁（如果PCB有）。
   - 测试发送：App发送字符串，PCB UART回显（如果ECHOBACK=1）。

3. **采样功能（32通道）**：
   - 连传感器（FPC到PCB 32针接口，从BOM_Readout32ch.csv查连接器）。
   - 弯曲手套/电阻：UART输出一行32值，如"123.4,567.8,...,999.9\r\n"（Ω，变化0-100k）。
   - 帧率：~500Hz（2ms），用Python 32ChResistanceGrapher.py连UART记录/绘图。
   - 无数据：检查MUX（GPIO11-14，示波器看切换），V_BIAS=1.202V（多用表），或main.c添加printf(adcReading)调试saadc_callback。

4. **无线集成**：
   - 烧录接收固件（wireless_rx_adc_code）到另一板/App。
   - PCB作为Central连接：观察接收端UART完整数据（无"ERROR: Invalid packet"）。
   - 性能：MTU=247下，分包少（~2-3包/帧），延迟<20ms。

5. **高级验证**：
   - RTT调试：J-Link连，SES > Debug > Start（断点main.c第994行）。
   - 功耗：用功率计测~5mA（采样+BLE），优化nrf_pwr_mgmt_run()。
   - PCB特定：从Reader32chv2.PDF查AIN4-7噪声（<1mV），Drill Files.zip确认层叠无EMI。

### 提示
- **全流程脚本**：用批处理.bat自动化（nrfjprog命令），或VS Code nRF扩展一键Build+Flash。
- **常见坑**：SoftDevice版本错（用S132 v6.1.1匹配SDK16）；路径有中文（改英文）；防火墙挡J-Link。
- **资源**：Nordic教程 https://infocenter.nordicsemi.com ，或DevZone论坛搜索"SES build nRF52832"。
- **更新文档**：Firmware_Guide.md可添加这些步骤，如果需要我编辑文件。

编译烧录成功后，您的PCB就能无线采集手套数据！如果报错（如"Build failed: ...saadc"），分享输出我诊断。下一步跑Python测试？