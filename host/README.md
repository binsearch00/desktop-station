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

UDP 消息通过 HMAC-SHA256 验证，Mac 单向发送到 D1S 的 UDP `44831`。消息内容为版本标记、UTC 毫秒、三个利用率百分比和一个状态码。状态消息不接受设备控制指令。固件验证时间窗口和递增时间戳，停止收到有效帧超过十五秒后清空显示。

[V0.3 开发记录](../docs/v0.3.md)
