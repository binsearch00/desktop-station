# 室外温湿度节点

使用 XIAO nRF52840、Grove Base for XIAO 和 Grove SHT40。室外节点通过 BLE 广播向 D1S 提供温湿度，目标续航至少三个月，电池容量待测量实际功耗后确定。

`examples/xiao-compile-check/` 是 V0.0 编译验证程序，启用 Bluefruit BLE 广播并调用 SHT40 的 I²C 测量接口。工具链使用 Seeed nRF52 Boards `1.1.13`，目标为 `Seeeduino:nrf52:xiaonRF52840`，SHT40 库为 Sensirion I2C SHT4x `1.0.0`。测量值的广播格式、电量上报与低功耗休眠在室外节点里程碑设计。
