# D1S 固件

| 目录 | 源码基线 | 内容 |
| --- | --- | --- |
| `esp32/` | Seeed `77edb8d2b9a92fc67965c1b2d4a838f0d09a1800` | `indicator_basis`、`indicator_openai` 和原厂共享组件 |
| `rp2040/` | Seeed `8b4091127994c5bf1f4d1b5371c32436eca67be8` | `indicator_rp2040` 原厂传感器采集示例 |

源码和许可证来自 [Seeed ESP32-S3 仓库](https://github.com/Seeed-Solution/SenseCAP_Indicator_ESP32/tree/77edb8d2b9a92fc67965c1b2d4a838f0d09a1800) 及 [Seeed RP2040 仓库](https://github.com/Seeed-Solution/SenseCAP_Indicator_RP2040/tree/8b4091127994c5bf1f4d1b5371c32436eca67be8)。两份 `timeapi_cert.pem` 是上游示例在编译时嵌入的公开证书。

ESP32-S3 使用 ESP-IDF `5.1.1`，在相应 `examples` 工程目录执行 `idf.py build`。RP2040 使用 Arduino-Pico `3.9.5`，目标板为 `rp2040:rp2040:seeed_indicator_rp2040`。依赖版本、实机验证和恢复记录见 [V0.0 开发记录](../../docs/v0.0.md)。

V0.1 在 `esp32/examples/indicator_basis` 上增量开发。未改动的 ESP32-S3 基线可从 `v0.0.1` 取得。天气位置和时区配置见 [V0.1 记录](../../docs/v0.1.md)。

V0.2 在同一工程增加室内环境摘要与读数状态，继续接收 RP2040 的原厂串口数据。[V0.2 记录](../../docs/v0.2.md)
