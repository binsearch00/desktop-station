"""Discover a paired D1S on explicitly selected LAN interfaces."""

from dataclasses import dataclass
import hashlib
import hmac
from ipaddress import IPv4Address, IPv4Interface, IPv4Network
import secrets
import socket
import sys
import time

import psutil

PORT = 44831
PRIVATE_NETS = tuple(map(IPv4Network, ("10.0.0.0/8", "172.16.0.0/12", "192.168.0.0/16")))


@dataclass(frozen=True)
class Link:
    name: str
    interface: IPv4Interface

    def permits(self, address):
        net = self.interface.network
        return (address in net and address not in
                (self.interface.ip, net.network_address, net.broadcast_address))


def local_links(names):
    # 网卡地址和掩码可能在休眠、重启路由器或切换网络后改变，每轮都重新读取。
    addresses = psutil.net_if_addrs()
    for name in dict.fromkeys(names):
        for entry in addresses.get(name, ()):
            if entry.family != socket.AF_INET or not entry.netmask or not entry.broadcast:
                continue
            interface = IPv4Interface(f"{entry.address}/{entry.netmask}")
            net = interface.network
            if (net.prefixlen <= 30 and any(net.subnet_of(lan) for lan in PRIVATE_NETS)
                    and str(net.broadcast_address) == entry.broadcast):
                yield Link(name, interface)


def signed(key, payload):
    return payload + hmac.digest(key, payload, hashlib.sha256)


def probe(transport, key, link, candidate=None, timeout=0.8):
    # 广播只用来问地址。新的随机数让上一轮的回复无法确认本轮的接收端。
    destination = candidate or link.interface.network.broadcast_address
    challenge = link.interface.ip.packed + secrets.token_bytes(16)
    transport.sendto(signed(key, b"DSQ1" + challenge), (str(destination), PORT))
    deadline = time.monotonic() + timeout
    while True:
        remaining = deadline - time.monotonic()
        if remaining <= 0:
            return None
        transport.settimeout(remaining)
        try:
            raw, (source, port) = transport.recvfrom(61)
        except socket.timeout:
            return None
        if port != PORT or len(raw) != 60:
            continue
        peer = IPv4Address(source)
        if not link.permits(peer) or (candidate is not None and peer != candidate):
            continue
        # 直接按 UDP 来源重建回复。签名同时覆盖两端地址和本轮随机数。
        expected = signed(key, b"DSA1" + challenge + peer.packed)
        if hmac.compare_digest(raw, expected):
            return peer


class Discovery:
    def __init__(self, names, hint=None):
        self.names = names
        self.address = hint
        self.preferred = None

    def send(self, key, packet):
        links = list(local_links(self.names))
        links.sort(key=lambda link: link.name != self.preferred)
        for link in links:
            try:
                with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as transport:
                    # 同一台 Mac 可能有两个同网段的地址。让握手和心跳走同一块网卡。
                    if sys.platform == "darwin":
                        bound_if = getattr(socket, "IP_BOUND_IF", 25)  # macOS netinet/in.h
                        transport.setsockopt(socket.IPPROTO_IP, bound_if,
                                             socket.if_nametoindex(link.name))
                    transport.bind((str(link.interface.ip), 0))
                    peer = None
                    if self.address and link.permits(self.address):
                        try:
                            peer = probe(transport, key, link, self.address)
                        except OSError:
                            # 旧租约被释放时，系统可能直接返回 No route to host。
                            # 仍要在同一张网卡上尝试广播。
                            pass
                    if not peer:
                        transport.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
                        peer = probe(transport, key, link)
                    if peer:
                        transport.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 0)
                        transport.sendto(packet, (str(peer), PORT))
                        self.preferred = link.name
                        self.address = peer
                        return link.name, peer
            except OSError:
                # 网卡可能在本轮检查后下线，允许另一张网卡继续发现。
                continue
        return None
