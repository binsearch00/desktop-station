# 室外温湿度节点

使用 XIAO nRF52840、Grove Base for XIAO 和 Grove SHT40。室外节点通过 BLE 广播向 D1S 提供温湿度，目标续航至少三个月，电池容量待测量实际功耗后确定。

`examples/xiao-compile-check/` 是 V0.0 编译验证程序，启用 Bluefruit BLE 广播并调用 SHT40 的 I²C 测量接口。工具链使用 Seeed nRF52 Boards `1.1.13`，目标为 `Seeeduino:nrf52:xiaonRF52840`，SHT40 库为 Sensirion I2C SHT4x `1.0.0`。测量值的广播格式、电量上报与低功耗休眠在室外节点里程碑设计。

## V0.4 节点验证固件

`outdoor-node/` 每五秒从 Grove SHT40 读取一组数据。USB 串口输出采样序号、温度、湿度和广播结果。采样成功时，节点以约 500 毫秒的间隔重复广播该采样。下一次采样前停止上一份广播，传感器出错时等待下一轮采样。

本机连接的开发板识别为 XIAO nRF52840 Sense，使用 `Seeeduino:nrf52:xiaonRF52840Sense` 构建。USB 串口速率为 115200。

BLE 广播使用 128 位 Service Data（AD 类型 `0x21`），UUID 为 `e05e9d91-b93d-46b4-8b08-997351e39185`。UUID 后是七字节数据，多字节字段为小端序。

| 字节偏移 | 数据 |
| --- | --- |
| 0 | 协议版本，当前为 `1` |
| 1–2 | 16 位采样序号，溢出后回绕 |
| 3–4 | 有符号温度，单位 0.01 °C |
| 5–6 | 无符号相对湿度，单位 0.01% RH |

### 节点实测

- 通过 Seeed Arduino 的串口 DFU 写入 XIAO nRF52840 Sense 应用，设备重启后重新出现 USB 串口。
- 从 USB 串口和 Mac CoreBluetooth 独立读取数据。短扫描捕捉到两组匹配值，延长后收到四组广播，其中连续三组与串口的序号、温度和湿度完全一致。
- 本次以 USB 供电验证节点。D1S 的接收与首页显示见 [V0.4 验证记录](../../docs/v0.4.md)。
