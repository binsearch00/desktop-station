# Desktop Station｜桌面空间站

个人软硬件 DIY 项目，立项于 2026-11-24。SenseCAP Indicator D1S 是可独立运行的桌面气象与环境信息终端。时钟、天气和本地传感器数据由 D1S 处理，Mac mini 通过局域网提供电脑及 AI 状态等扩展信息。

- D1S 使用 ESP32-S3 驱动屏幕及网络功能，RP2040 负责采集室内传感器。已连接原配 AHT20。
- 室外节点使用 XIAO nRF52840 和 Grove SHT40，通过 BLE 广播温湿度。电池续航暂定至少三个月，待实测功耗后选型。
- Mac mini 联动优先验证 Codex 桌面客户端的实际状态来源。使用额度等数据项待验证。

## 开发起点

V0.0 已建立可复现的原厂源码和编译基线，完成 ESP32-S3 实机烧录、整片恢复和启动验证。接下来的里程碑依次是时钟与天气、室内环境、Mac 联动、BLE 室外节点，然后推进历史数据、功耗与界面优化。

项目各部分随迭代加入。D1S 与室外节点固件分别放在 `firmware/indicator` 和 `firmware/outdoor-sensor`，Mac 服务放在 `host`，界面素材和硬件资料分别放在 `ui` 和 `hardware`，开发与测试记录放在 `docs`。

[V0.0 开发记录](docs/v0.0.md)
