"""Push authenticated Mac status datagrams to Desktop Station."""

import argparse
import hashlib
import hmac
import ipaddress
from pathlib import Path
import socket
import struct
import time

import psutil

from codex_status import summarize

PORT = 44831
FORMAT = struct.Struct("!4sQ4B")


def pack_status(key, timestamp_ms, cpu, memory, disk, codex):
    payload = FORMAT.pack(b"DSH1", timestamp_ms, cpu, memory, disk, codex)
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
    parser.add_argument("--target", required=True, type=ipaddress.IPv4Address)
    parser.add_argument("--key-file", required=True, type=Path)
    parser.add_argument("--once", action="store_true", help="Send one measurement and exit")
    args = parser.parse_args()
    if args.target.is_global or args.target.is_multicast or args.target.is_unspecified:
        parser.error("target must be a non-global unicast LAN IPv4 address")
    try:
        key = bytes.fromhex(args.key_file.read_text().strip())
    except (OSError, ValueError) as error:
        parser.error(f"cannot read key file: {error}")
    if len(key) != 32:
        parser.error("key file must contain 32 bytes represented as hex")

    psutil.cpu_percent(interval=0.2)
    target = (str(args.target), PORT)
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as transport:
        while True:
            packet = pack_status(key, time.time_ns() // 1000000, *measure(), summarize())
            try:
                transport.sendto(packet, target)
            except OSError as error:
                if args.once:
                    raise
                print(f"Desktop Station send failed: {error}", flush=True)
            if args.once:
                return
            time.sleep(5)


if __name__ == "__main__":
    main()
