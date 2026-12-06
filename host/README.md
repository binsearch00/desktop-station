# Mac mini 联动

Mac mini 通过局域网提供主机在线状态、CPU／内存／磁盘使用情况，以及 Codex 和其他 AI 工具的状态。D1S 独立处理时间、天气和环境传感器功能。

## 本机运行

Mac 状态发送器需要 Python 3.9 或更新版本。安装 `host/requirements.txt` 后，在仓库根目录运行以下命令。地址取 D1S 当前的局域网 IPv4。

```sh
python3 host/bridge.py --target 192.168.1.25 --key-file work/v0.3/host-private/mac-link.key
```

本地密钥文件应包含 64 个十六进制字符。D1S 编译时的 `CONFIG_STATION_HOST_LINK_KEY` 使用同一密钥。地址、密钥、生成配置和运行记录放在 Git 忽略的 `work/` 下。`--once` 发送一次后退出，便于测试。Mac 每五秒发送一次，从 `0.3.1-dev` 起，D1S 在首页 **Mac mini** 卡片直接显示在线状态、CPU、内存、数据卷使用率及 Codex 状态。

## Codex 项目状态

将 `host/codex-hooks.json` 安装为项目内的 `.codex/hooks.json`。如果已有 Hooks，保留原配置并合并条目。配置只针对这个项目，桌面客户端第一次使用前需要在 **Settings → Hooks** 或输入框旁的 **Review hooks** 审核。Hook 命令不输出审批结果，传给发送器的只有状态和时间。从 `0.3.2-dev` 起，首页显示 `Codex project`。缺少近期事件时显示 `No data`。[Codex Hooks](https://learn.chatgpt.com/docs/hooks)

在 ChatGPT 桌面端将仓库根目录添加为本地 Codex 项目，按提示信任项目，然后在项目聊天里审核 `Desktop Station project status` 的 Hooks。审核后从该项目发起一次持续超过五秒的任务，检查 D1S 首页是否先显示 `Running`，再显示 `Turn finished`。使用其他工作目录的聊天不会触发这些项目 Hooks。Mac 发送器每五秒同步一次，短任务可能直接显示 `Turn finished`。

其他本地项目也可以调用同一个状态脚本。AI Content Factory 使用本机项目目录下的 `.codex/hooks.json`，直接指向 Desktop Station 的 `host/codex_status.py`。两个项目的 Hook 状态合并到 D1S 的 `Codex project` 一栏，优先显示需要审批的任务，其次显示运行中的任务。这一栏跟踪 Codex 项目任务的生命周期。

从 D1S 固件 `0.5.9-dev` 起，在发送器启动命令加 `--codex-quiet-status`，可把超过 10 分钟未收到新 Hook、仍有运行记录的任务显示为 `Running? No recent events`。新任务、待审批和近期结果优先显示。收到该会话的停止或中断事件即更新状态，缺少结束事件的记录最多保留 24 小时。历史固件沿用原启动命令，在此期间显示 `Running`，并继续接收 CPU、内存、磁盘和额度。

## Codex 账号额度

从 D1S 固件 `0.3.3-dev` 起，可为发送器增加参数 `--codex-command /Applications/ChatGPT.app/Contents/Resources/codex-cli/bin/codex`。发送器用桌面端内置的 Codex 读取当前登录账号的通用额度，每 120 秒查询一次，并继续每五秒发送局域网心跳。查询失败时，成功读取的额度最多保留十分钟。窗口重置时间已过时，会等待新读数。[App Server 额度接口](https://learn.chatgpt.com/docs/app-server#6-rate-limits-chatgpt)

UDP 消息通过 HMAC-SHA256 验证，Mac 单向发送到 D1S 的 UDP `44831`。`DSH1` 传输时间戳、三个利用率百分比和项目状态。启用额度时，`DSH2` 另传输 5 小时及每周窗口的剩余百分比与 UTC 重置时间。`0.3.3-dev` 两种心跳都能接收。固件验证时间窗口和递增时间戳，停止收到有效帧超过十五秒后清空显示。

## 按网卡识别 Mac mini

在 D1S 固件的本地构建配置中设置 `CONFIG_STATION_HOST_LINK_MAC`，填入 Mac mini 在当前局域网使用的网卡地址，格式为 `00:11:22:33:44:55`。同时使用有线和 Wi-Fi 时，第二个地址填入 `CONFIG_STATION_HOST_LINK_ALT_MAC`。两个字段留空时，沿用仅凭签名和时间戳验证的模式。

启用后，D1S 先检查心跳签名和时间戳，再通过 IPv4 ARP 核对同网段发送端的网卡地址。Mac mini 更换 IP 后，D1S 要能通过 ARP 解析到已登记的网卡才能继续接收。代理 ARP 可能返回中转设备的 MAC，客户端隔离可能阻止邻居解析，两种情况都可能使联动持续显示 Offline。Wi-Fi 使用私有地址时，登记该网络上实际使用的地址。ARP 地址暂时不可用时，D1S 会请求解析并等待后续心跳。[ESP-IDF 网络接口文档](https://docs.espressif.com/projects/esp-idf/en/v5.1.1/esp32s3/api-reference/network/esp_netif.html)

在 macOS 的终端中用 `ifconfig en0` 和 `ifconfig en1` 核对当前接口的 `ether` 值。受限环境可能返回 `02:00:00:00:00:00`。构建会拒绝该占位值并提示对应配置项。

`bridge.py --target` 填的是 **D1S 的接收地址**。D1S 更换自己的 IP 后，需要把状态发送服务指向新的接收地址。

[V0.3 开发记录](../docs/v0.3.md)
