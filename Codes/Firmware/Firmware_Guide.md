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
