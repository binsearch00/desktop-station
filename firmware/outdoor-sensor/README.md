# 室外温湿度节点

使用 XIAO nRF52840、Grove Base for XIAO 和 Grove SHT40。室外节点通过 BLE 广播向 D1S 提供温湿度，目标续航至少三个月，电池容量待测量实际功耗后确定。

`examples/xiao-compile-check/` 是 V0.0 编译验证程序，启用 Bluefruit BLE 广播并调用 SHT40 的 I²C 测量接口。工具链使用 Seeed nRF52 Boards `1.1.13`，目标为 `Seeeduino:nrf52:xiaonRF52840`，SHT40 库为 Sensirion I2C SHT4x `1.0.0`。测量值的广播格式、电量上报与低功耗休眠在室外节点里程碑设计。

## V0.5 节点广播节奏

`outdoor-node/` 约每十秒从 Grove SHT40 读取一组数据。采样成功后，节点以约 500 毫秒的间隔广播 2.5 秒，停止广播后等待下一次采样。传感器出错时等待下一轮采样。USB 串口输出采样序号、温度、湿度和广播启动结果。

按名义间隔估算，每十秒的 BLE 广播事件由约 20 次降为约 5 次，SHT40 转换次数减半。两次广播之间通过 Arduino 的任务延时等待。整机平均电流和续航待电池供电实测。D1S 仍按 30 秒无新采样将数据标为失效。

### V0.5 实机验证

- 写入前，XIAO 的 V0.4 固件经 USB 串口测得相邻采样间隔为 5.01 秒。保留了可重新写入的 V0.4 DFU 应用包。
- V0.5 通过 Seeed Arduino 的串口 DFU 写入 XIAO 应用，设备重启后重新出现 USB 串口。连续七次采样的六段间隔均为 10.00 秒（保留两位小数）。
- D1S 继续使用 `0.4.0-dev`。相隔约 61 秒的两条 D1S 接收记录与 XIAO 串口中的采样序号、温度和湿度逐项一致。

## 构建目标与 BLE 协议

本机连接的开发板识别为 XIAO nRF52840 Sense，使用 `Seeeduino:nrf52:xiaonRF52840Sense` 构建。USB 串口速率为 115200。

BLE 广播使用 128 位 Service Data（AD 类型 `0x21`），UUID 为 `e05e9d91-b93d-46b4-8b08-997351e39185`。XIAO `0.5.2-node-dev` 发送十二字节 V4 数据。D1S `0.5.10-dev` 同时接收七字节 V1、九字节 V2 和十字节 V3。V1 的电量和供电状态显示为未知。V4 使用可省略 Flags 的不可连接广播，将完整包长控制在 30 字节。[Bluetooth Core Specification Supplement §1.3](https://www.bluetooth.com/wp-content/uploads/Files/Specification/HTML/CSS_v14/out/en/core-supplementary-features/data-types-specification.html)

| 字节偏移 | 数据 |
| --- | --- |
| 0 | 协议版本，当前为 `4` |
| 1–2 | 16 位小端序采样序号，溢出后回绕 |
| 3–4 | 小端序有符号温度，单位 0.01 °C |
| 5–6 | 小端序无符号相对湿度，单位 0.01% RH |
| 7 | V2 起的电量，`0–100` 表示百分比，`0x80–0x84` 表示 0–4 格，`0xFF` 表示未知 |
| 8 | V2 为电源状态。V3 起低三位保留电源状态，高五位携带固件版本的高五位。电源状态 `0` 未知、`1` 有 USB、`2` 无 USB、`3` 充电中、`4` 未充电 |
| 9 | V3 起的固件版本低八位 |
| 10–11 | V4 起的小端序构建日期。第 15–9 位为年份减 2000，第 8–5 位为月份，第 4–0 位为日期。值 0 表示未上报 |

V3 起的 13 位固件版本按高位到低位依次为主版本 3 位、次版本 4 位、补丁版本 5 位和开发版标志 1 位。V4 的日期取自 XIAO 构建时的 `__DATE__`。About 保留本次 D1S 开机期间选定节点的最近一次上报。V1 和 V2 的版本及日期显示为 `Not reported`，V3 仅显示版本。升级时先烧写支持 V4 的 D1S，再更新 XIAO。

现有 XIAO 上报 USB 是否接入。电量字段一直为未知，Grove Base 的电池和充电状态尚未接入 XIAO。

### 在 D1S 绑定室外节点

首次部署时，可只开启要配对的 XIAO。D1S 会在串口日志打印 `Outdoor node AA:BB:CC:DD:EE:FF`。将实际地址填入 D1S 本地构建配置的 `CONFIG_STATION_OUTDOOR_BLE_ADDRESS` 后重新构建，绑定在 D1S 重启后仍生效。留空时，D1S 每次启动选择第一个有效节点，并在本次运行中一直保留该选择。原节点离线时读数失效，历史留空。更换节点时更新配置，或在留空模式下重启 D1S 重新选择。

## V0.4 节点实测

`v0.4.0-node-dev` 每五秒采样一次，在下次采样前持续以约 500 毫秒的间隔广播。

- 通过 Seeed Arduino 的串口 DFU 写入 XIAO nRF52840 Sense 应用，设备重启后重新出现 USB 串口。
- 从 USB 串口和 Mac CoreBluetooth 独立读取数据。短扫描捕捉到两组匹配值，延长后收到四组广播，其中连续三组与串口的序号、温度和湿度完全一致。
- 本次以 USB 供电验证节点。D1S 的接收与首页显示见 [V0.4 验证记录](../../docs/v0.4.md)。
