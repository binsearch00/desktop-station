# 室外节点电池供电方案

2026-11-30 · 原理图评审与充电芯片识别。当前实机已验证 USB 供电和 BLE 测温湿度。电池充电、电源切换、实际电流和续航待实测。

## 硬件决定

- 保留现有 XIAO nRF52840、Grove Base for XIAO（`103020312`）和 Grove SHT40。现有主控已按 XIAO nRF52840 Sense 目标编译、烧录。现有 Grove Base 已通过芯片顶标确认采用 ETA6003 充电方案。[现有构建与实机记录](../firmware/outdoor-sensor/README.md)
- 电池暂定 103450、单节 3.7 V 标称、约 2000 mAh、带保护板的聚合物锂电池。电池型号以供应商规格书为准，核对 4.2 V 充电、允许充电电流、充放电温度以及实际尺寸和线序。103450 是尺寸规格，充电参数需按具体电芯核对。
- 电池只接 Grove Base 的 J9 电池焊孔，焊接 PH2.0 配套插座引线，保留底板开关。两版图纸都是 J9.2 经开关接电池正极通路，J9.1 接地。上电前在实物上核对焊孔、插头两端极性和开关通断。引线安装带绝缘和应力释放，XIAO 自身的 BAT 焊盘保持空置。PH2.0 指可插拔接头规格，底板焊孔由引线适配。[v1.0 原理图归档](https://files.seeedstudio.com/wiki/Grove-Shield-for-Seeeduino-XIAO/res/Grove_Shield_for_Seeeduino_XIAO_v1.0.rar) · [v1.2 原理图，第 3 页](https://files.seeedstudio.com/wiki/Grove-Shield-for-Seeeduino-XIAO/res/Grove_Shield_for_Seeeduino_XIAO_v1.0_SCH.pdf#page=3)
- 暂不采购独立电量计。沿用现有 Arduino 编译、USB 串口调试和 DFU 流程。本阶段记录设计决定，电池到货后开展硬件验证。

## 底板版本和充电参数

实物充电芯片顶标为 `ETA6003`，包装标示出厂日期为 2026-10-21。板和包装未见修订号，电池供电验证以 Seeed 的 ETA6003 v1.0 图纸为基线。按该图纸估算，快充电流约 **417 mA**，终止电流约 **42 mA**，电池温度检测禁用。装配阻值和实际充电电流待实测。

Seeed 在 2025-12-30 发布 PCN20251230-001，同一 SKU 的 PMIC 从 ETA6003 改为 BQ24070。实物优先看 PCB 版本和芯片顶标。旧芯片可找 `ETA6003`，新版 BQ24070RHLR 的 TI 封装标识为 `BRQ`。Seeed 的 Wiki 将新版 PDF 链接写成 v1.0，PDF 标题栏和对应 KiCad 文件实际都是 v1.2。旧图可从 Seeed 的 Eagle 附件中获取。[Seeed PCN](https://files.seeedstudio.com/wiki/Grove-Shield-for-Seeeduino-XIAO/res/PCN-103020312-Seeed%20Studio%20Grove%20Base%20for%20XIAO.pdf) · [v1.0 设计归档](https://files.seeedstudio.com/wiki/Grove-Shield-for-Seeeduino-XIAO/res/Grove_Shield_for_Seeeduino_XIAO_v1.0.rar) · [v1.2 KiCad 归档](https://files.seeedstudio.com/wiki/Grove-Shield-for-Seeeduino-XIAO/res/Grove_Shield_for_Seeeduino_XIAO_v1.2_KiCad_SCH_PCB.zip) · [TI BQ24070 数据手册](https://www.ti.com/lit/ds/symlink/bq24070.pdf)

| 底板修订 | 原理图快充设定 | 正常充电终止 | 温度检测 |
| --- | --- | --- | --- |
| v1.0，ETA6003 | ISET1 与 ISET2 均为 2.4 kΩ，按芯片公式约 **417 mA** | 4.2 V 恒压阶段降至约 10% 快充电流，约 **42 mA** | R18 把 NTC 输入接地，图纸配置禁用电池温度检测 |
| v1.2，BQ24070RHLR | ISET1 的 R2 为 2.1 kΩ，MODE 和 ISET2 在 VBUS 存在时为高。按 `2.5 × 425 / 2100` 算得典型 **506 mA** | 4.2 V 恒压阶段，MODE 高时约 10% 快充电流，约 **51 mA**。R33 的标称快充安全定时约 **8.1 小时** | TS 经 R18 接板载 10 kΩ NTC R20，感测底板附近温度。J9 两针没有电芯测温通道 |

这些是按原理图和数据手册得出的设定值。实际电池侧电流受电池电压、器件差异、USB 电源与线缆压降、系统负载及热限流影响。Seeed 产品 PDF 写 400 mA（Max），Wiki 写 500 mA（Max），本机以已确认的 ETA6003 方案为依据，结合装配阻值和电池侧实测确认充电表现。充电灯熄灭也可能对应暂停或故障，验收时同时看电池端电压和电流。[ETA6003 数据手册](https://www.eta-semi.com/wp-content/uploads/2022/03/ETA6003_V2.7.pdf) · [TI BQ24070 数据手册](https://www.ti.com/lit/ds/symlink/bq24070.pdf) · [Seeed 产品 PDF](https://files.seeedstudio.com/Bazaar/product_pdf/103020312.pdf) · [Seeed Wiki](https://wiki.seeedstudio.com/Grove-Shield-for-Seeeduino-XIAO-embedded-battery-management-chip/)

## USB 供电、自动切换与稳压兼容性

两版均有硬件电源路径。USB-C 的 VBUS 通过 XIAO `5V` 排针给 Grove Base 充电芯片的输入供电。底板充电芯片给电池充电，同时通过 `SYS` 或 `OUT` 供给底板 ETA3410 降压器。拔 USB 后，开关处于接通位置时，电池可经底板 PMIC 的内部电源路径供给 ETA3410。调试和烧录仍走 XIAO 自己的 Type-C 数据线。底板 SW1 串在电池正极，断开时也会断开充电。此时插入 USB，节点仍可由 USB 供电。两版原理图支持这些模式。插拔瞬间能否无重启需在电池满电、中档和低电量条件下实测。[Grove Base v1.0 图纸](https://files.seeedstudio.com/wiki/Grove-Shield-for-Seeeduino-XIAO/res/Grove_Shield_for_Seeeduino_XIAO_v1.0.rar) · [Grove Base v1.2 图纸](https://files.seeedstudio.com/wiki/Grove-Shield-for-Seeeduino-XIAO/res/Grove_Shield_for_Seeeduino_XIAO_v1.0_SCH.pdf#page=3) · [XIAO Sense 原理图](https://files.seeedstudio.com/wiki/XIAO-BLE/Seeed_Studio_XIAO_nRF52840_PDF.pdf#page=3)

底板 ETA3410 输出与 XIAO Sense 板载 SGM2040 LDO 输出在 `3V3` 排针直接并接，并共同供给 SHT40。插 USB 时两路可能同时参与供电，电流分配受两路输出设定、误差和瞬态影响。电池模式由底板在共用 `3V3` 上给 XIAO 供电。ETA3410 是降压器，低电量时应检查输出随输入下降、启动边界和掉电复位。SGM2040 手册列有反向电流保护与关断输出放电，实际组合的反向电流和关断行为仍需测量。电池模式下检查闲置 USB VBUS 是否被反供，并区分高阻表读到的悬浮电压与可持续供电的回流。[ETA3410 数据手册](https://files.seeedstudio.com/wiki/Grove-Shield-for-Seeeduino-XIAO/res/ETA3410.pdf) · [SGM2040 数据手册](https://www.sg-micro.com/rect/assets/9d7e04e6-7450-4c5c-b94c-fa500b90b628/SGM2040.pdf) · [XIAO Sense 原理图](https://files.seeedstudio.com/wiki/XIAO-BLE/Seeed_Studio_XIAO_nRF52840_PDF.pdf#page=3)

底板充电芯片、ETA3410 和它的反馈分压、电池保护板及传感器都会影响整机待机功耗。ETA3410 数据手册在指定条件下的输入静态电流典型值约 30 µA，板载反馈分压在 3.3 V 时约再消耗 27 µA（输出侧）。这些数据用于判断测量量级。整机平均电流以电池侧测量为准，分别记录开关关断漏耗、开机平均电流和 BLE 峰值。现阶段也可先做长时间运行验证。按 2000 mAh 理想容量估算，90 天对应平均约 0.93 mA，180 天约 0.46 mA，实际可用容量还受温度、老化及系统截止电压影响。[ETA3410 数据手册](https://files.seeedstudio.com/wiki/Grove-Shield-for-Seeeduino-XIAO/res/ETA3410.pdf) · [节点现有广播节奏](../firmware/outdoor-sensor/README.md#v05-节点广播节奏)

## 电池到货后的硬件验证

1. **无电池核线。** 记录开关通断位置，结合已确认的 ETA6003 顶标核对实际板卡。核对 PH2.0 线序、J9 极性、`5V`/`3V3` 和电池通路，确认没有短接。单独用 USB 验证节点及 SHT40。
2. **先验证室温充电。** 核对电芯规格允许的充电电流，首次充电使用有足够电流余量且可限流的 5 V 电源，记录电池正极回路中的充电电流、末端电压、电流回落和设备温升。用开关验证电池通路接通与断开。USB 输入电流包含节点负载，电池侧电流单独测量。验证电源条件合适后，再将带电池的整机接到 Mac 验证串口、DFU 和供电并行工作。
3. **验证切换与反供。** 在开关接通时重复插拔 USB，观察 `3V3` 瞬态、XIAO 是否重新启动和 BLE 采样序号是否连续。拔 USB 后检查 USB VBUS，并在安全电量范围内覆盖较低电压和 BLE 发射时的供电。USB 串口随拔线消失是预期现象，序号与恢复后的启动迹象用于区分供电复位。DFU 本身会重启，单独记录。
4. **验证续航。** 从一次已确认充电完成开始，用现有采样和 BLE 广播节奏记录时间、环境温度、离线与恢复情况。接收中断先记录为离线，结合电池电压或供电检查再判定结束原因。以实测时长评估至少三个月、争取半年的目标。

冬季取回室内充电，待电芯本体回到该电池规格书允许的温度范围，且接头和外壳内无凝露，再接 USB。普通聚合物锂电池按不低于 0 °C 的通用底线处理，并以具体电池规格更严格的限制为准。本机对应的 ETA6003 图纸禁用了电池温度检测，充电前需确认电芯温度符合规格。产品列出的底板工作温度适用于电路板。[TI 单节锂电池 JEITA 充电说明](https://www.ti.com/lit/an/slyt365/slyt365.pdf)

## 电量监测分期

- **第一阶段观察在线情况并实测续航。** D1S 依据新的有效 BLE 采样显示在线或失效，沿用现有 30 秒失效判定，后续增加最后一次数据更新时间、连续在线时长和历史离线区间。D1S 重启或未监听期间标为观测空档。现有 BLE 采样序号会回绕，接收端记录的是连续可观测时间；精确节点开机时长需日后由节点上报。离线可由供电、无线遮挡等多种原因造成，先保留离线状态。[现有 BLE 接收记录](v0.4.md)
- **第二阶段按实测结果选型。** A 方案从 Grove Base 电池端以电阻分压接到 XIAO 空闲 ADC，核对最高电池电压、ADC 范围、分压漏耗与校准。电压可用于低电压预警，若要估算百分比需考虑负载、温度和电芯曲线。B 方案选用 MAX17048 等专用电量计，采样端接实际电池，评估静态功耗和 I²C 接线。任一方案通过现有 BLE 路径扩展电量字段，沿用旧节点温湿度兼容性，并增加低电量提醒。
- XIAO 板载电池 ADC 的分压接在 XIAO 自身 `VBAT`/`BAT0`。本方案的电芯在 Grove Base 的另一条电池网络上，板载电池 ADC 读数不可用作该电芯电压。[XIAO Sense 原理图，Battery charge](https://files.seeedstudio.com/wiki/XIAO-BLE/Seeed_Studio_XIAO_nRF52840_PDF.pdf#page=3)

### Outdoor 电池状态开发版

- D1S 的 Outdoor 卡保留温湿度、在线状态和历史页入口。收到百分比时显示数字和电池图标，收到粗略电量时显示四格档位。未收到有效电量时显示 `BAT --`。BLE 数据过期时清除当前电量和充电状态。
- 当前 XIAO 固件通过 nRF52840 的 VBUS 检测上报 `USB` 或 `No USB`，支持连接 USB 电源适配器时检测 VBUS。实际充电状态须从底板充电管理电路取得，取得有效数据才显示 `Charging` 或 `Not charging`。旧版广播的充电状态显示为 `Chg --`。[Nordic nRF52840 USB 供电检测](https://docs.nordicsemi.com/r/bundle/ps_nrf52840/page/power.html)
- BLE Service Data v2 保留原有序号和温湿度字段，在后面增加两个字节。电量字节以 `0–100` 表示百分比，`0x80–0x84` 表示 0–4 格，`0xff` 表示未知。电源状态字节的 `0–4` 依次表示未知、检测到 USB、未检测到 USB、正在充电、未充电。v2 广播连同 Flags 共 30 字节。新版 D1S 同时接收 v1 和 v2，实机升级顺序为 D1S、XIAO。
- D1S 与 XIAO 均已编译。480×480 原生渲染验证了电量缺测、有效百分比、四格电量、USB 状态、充电状态、30 秒失效和历史页入口。电池到货后实测 USB 拔插和 VBUS 上报。
- 2026-11-30 先校验并备份 D1S 的 8 MiB Flash，再写入并校验 ESP32-S3 应用分区。D1S `0.5.6-dev` 先收到旧版 XIAO 广播，随后通过串口 DFU 更新 XIAO 应用，保留上一版 DFU 恢复包。更新后，两组 D1S 温湿度和序号与 XIAO 串口一致，另有两组 macOS 采集的 v2 广播与 XIAO 串口一致，均上报 USB 接通、电量未知。用户在 D1S 上确认显示 `BAT --` 和 `USB`。

## 外壳

电池到货并通过供电、充电和切换验证后，按实际包尺寸和线束弯折空间设计 3D 打印外壳。电池可拆卸，预留 Type-C 与电源开关操作空间。主控和电池舱防雨溅与凝露，SHT40 另设通风区域，避雨、防太阳直射并避开板上热源。BLE 天线附近留出非金属空间，电池和导线避开天线，装壳后再验通信和湿度响应。冬季按电芯温度规定取回室内充电。
