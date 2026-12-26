"""Push authenticated Mac status datagrams to Desktop Station."""

import argparse
import hashlib
import hmac
import ipaddress
from pathlib import Path
import socket
import struct
import threading
import time

import psutil

from codex_status import CodexState, summarize
from codex_quota import QuotaPoller
from discovery import Discovery, PORT

# 网络字节序与 D1S 的 host_status.c 对应。两种报文由 DSH1 和 DSH2 区分。
FORMAT = struct.Struct("!4sQ4B")
QUOTA_FORMAT = struct.Struct("!BIBI")


def pack_status(key, timestamp_ms, cpu, memory, disk, codex, quota=None):
    # 先拼接指标和可选额度，最后附加 HMAC。D1S 会用同一密钥核对负载。
    version = b"DSH1" if quota is None else b"DSH2"
    payload = FORMAT.pack(version, timestamp_ms, cpu, memory, disk, codex)
    if quota is not None:
        short, weekly = (window if window is not None else (255, 0) for window in quota)
        payload += QUOTA_FORMAT.pack(*short, *weekly)
    return payload + hmac.digest(key, payload, hashlib.sha256)


def measure():
    data_volume = "/System/Volumes/Data"
    disk = psutil.disk_usage(data_volume if Path(data_volume).exists() else "/")
    return (
        round(psutil.cpu_percent()),
        round(psutil.virtual_memory().percent),
        round(disk.percent),
    )


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--target", type=ipaddress.IPv4Address,
                        help="Fixed D1S address, or initial hint with --discover")
    parser.add_argument("--discover", nargs="+", metavar="INTERFACE",
                        help="Verify D1S before each update on these LAN interfaces")
    parser.add_argument("--key-file", required=True, type=Path)
    parser.add_argument("--once", action="store_true", help="Send one measurement and exit")
    parser.add_argument("--codex-command", type=Path, help="Read quota using this Codex executable")
    parser.add_argument("--codex-quiet-status", action="store_true",
                        help="Send the quiet-running status to D1S firmware 0.5.9 or later")
    args = parser.parse_args()
    if not args.target and not args.discover:
        parser.error("specify --target or --discover")
    if args.target and (args.target.is_global or args.target.is_multicast or args.target.is_unspecified):
        parser.error("target must be a non-global unicast LAN IPv4 address")
    try:
        key = bytes.fromhex(args.key_file.read_text().strip())
    except (OSError, ValueError) as error:
        parser.error(f"cannot read key file: {error}")
    if len(key) != 32:
        parser.error("key file must contain 32 bytes represented as hex")

    # 额度请求有网络等待，放在独立线程里，CPU 等读数仍约每五秒发送一次。
    quota = None
    if args.codex_command:
        quota = QuotaPoller(args.codex_command.resolve())
        if args.once:
            quota.refresh()
        else:
            threading.Thread(target=quota.poll, daemon=True).start()

    psutil.cpu_percent(interval=0.2)
    # 旧固件仍可用固定目标。开启发现后，固定地址只是提示，不能绕过握手。
    discovery = Discovery(args.discover, args.target) if args.discover else None
    last_peer = False
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as transport:
        while True:
            started = time.monotonic()
            codex = summarize()
            # 旧固件认识 Running。只有显式启用扩展状态时才发送新枚举值。
            if codex == CodexState.RUNNING_QUIET and not args.codex_quiet_status:
                codex = CodexState.RUNNING
            packet = pack_status(key, time.time_ns() // 1000000, *measure(), codex,
                                 quota.current() if quota else None)
            try:
                if discovery:
                    peer = discovery.send(key, packet)
                    if peer != last_peer:
                        if peer:
                            print(f"D1S verified on {peer[0]} at {peer[1]}", flush=True)
                        else:
                            print("D1S unavailable, withholding status", flush=True)
                        last_peer = peer
                    if args.once and not peer:
                        raise SystemExit("No authenticated D1S reply")
                else:
                    transport.sendto(packet, (str(args.target), PORT))
            except OSError as error:
                if args.once:
                    raise
                print(f"Desktop Station send failed: {error}", flush=True)
            if args.once:
                return
            time.sleep(max(0.1, 5 - (time.monotonic() - started)))


if __name__ == "__main__":
    main()
