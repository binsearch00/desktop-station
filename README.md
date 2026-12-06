# Desktop Station｜桌面空间站

个人软硬件 DIY 项目，立项于 2026-11-24。SenseCAP Indicator D1S 是可独立运行的桌面气象与环境信息终端。时钟、天气和本地传感器数据由 D1S 处理，Mac mini 通过局域网提供电脑及 AI 状态等扩展信息。

- D1S 使用 ESP32-S3 驱动屏幕及网络功能，RP2040 负责采集室内传感器。已连接原配 AHT20。
- 室外节点使用 XIAO nRF52840 和 Grove SHT40，通过 BLE 广播温湿度。暂定带保护板的 103450 单节锂聚合物电池，续航目标至少三个月，待实机验证。
- Mac mini 已向 D1S 提供接入项目的 Codex 任务状态，以及 5 小时和每周剩余额度与重置时间。

## 开发起点

V0.0 已建立可复现的原厂源码和编译基线，完成 ESP32-S3 实机烧录、整片恢复和启动验证。接下来的里程碑依次是时钟与天气、室内环境、Mac 联动、BLE 室外节点，然后推进历史数据、功耗与界面优化。

- [V0.1 时钟和天气](docs/v0.1.md)记录三日预报、固定城市和 IP 自动定位的配置方式。
- [V0.2 室内环境](docs/v0.2.md)记录四项传感器读数、首页摘要和串口数据验证。
- [V0.3 Mac mini 联动](docs/v0.3.md)记录局域网状态与 Codex 桌面 Hooks。
- [V0.4 室外 BLE 温湿度](docs/v0.4.md)记录室外节点接收、首页显示与验证。
- [V0.5 节点功耗与温湿度趋势](docs/v0.5.md)记录 BLE 广播节奏和 D1S 本地历史页。
- [室外节点电池供电方案](docs/outdoor-node-battery.md)记录底板版本、充电与电源路径，以及到货后的验证步骤。
- [D1S 固件](firmware/indicator/)包含已验证的 ESP32-S3 和 RP2040 原厂源码。
- [室外节点固件](firmware/outdoor-sensor/)包含 XIAO nRF52840 的 BLE 与 SHT40 编译验证程序。
- [Mac 联动](host/)、[界面](ui/)与[硬件](hardware/)记录各部分的开发范围。
- [V0.0 开发记录](docs/v0.0.md)包含工具链、实机验证与恢复结果。

Mac 本地的工具链、构建目录和实机恢复备份存放于 `work/`。

## 从哪里读代码

1. 从 D1S 的 [main.c](firmware/indicator/esp32/examples/indicator_basis/main/main.c) 看开机顺序。它先准备屏幕和事件队列，再由 [indicator_model.c](firmware/indicator/esp32/examples/indicator_basis/main/model/indicator_model.c) 启动采集、网络和时钟。
2. 选一条数据跟到底。[室外节点程序](firmware/outdoor-sensor/outdoor-node/outdoor-node.ino) 采样并广播，[D1S 的 BLE 接收任务](firmware/indicator/esp32/examples/indicator_basis/main/model/indicator_outdoor_ble.c) 收包后发送 `VIEW_EVENT_OUTDOOR_SAMPLE`。[界面事件处理](firmware/indicator/esp32/examples/indicator_basis/main/view/indicator_view.c) 用同一份数据更新首页、历史和 About。
3. 看 Mac 联动时，从 [bridge.py](host/bridge.py) 的发送循环开始。它汇总本机指标、[Codex 项目状态](host/codex_status.py)和[额度](host/codex_quota.py)，再发给 [D1S 的心跳接收任务](firmware/indicator/esp32/examples/indicator_basis/main/model/indicator_host_link.c)。
