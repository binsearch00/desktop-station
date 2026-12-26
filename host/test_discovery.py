"""在本机模拟换租约与丢包。用实际固件的 C 函数组装回复，不访问局域网。"""
import ctypes
from ipaddress import IPv4Address, IPv4Interface
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch

import discovery as d

KEY = bytes(range(32))
MAC = d.Link("en0", IPv4Interface("192.168.7.98/25"))
WIFI = d.Link("en1", IPv4Interface("192.168.7.111/25"))
OLD = IPv4Address("192.168.7.20")
NEW = IPv4Address("192.168.7.101")
BCAST = MAC.interface.network.broadcast_address
STATUS = b"DSH2-test"


def as_uint(ip):
    # 与 lwIP 一致，内存里的四个字节保留网络顺序。
    return int.from_bytes(ip.packed, sys.byteorder)


class DiscoveryTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        root = Path(__file__).resolve().parents[1]
        build = root / "work/tests"
        build.mkdir(exist_ok=True, parents=True)
        source = root / "firmware/indicator/esp32/examples/indicator_basis/main/model"
        with tempfile.TemporaryDirectory(dir=build) as temp:
            lib = Path(temp) / "discovery.so"
            subprocess.run(["cc", "-Wall", "-Wextra", "-Werror", "-shared", "-fPIC",
                            str(source / "host_discovery.c"), "-o", str(lib)], check=True)
            cls.answer = ctypes.CDLL(str(lib)).host_discovery_answer
            cls.answer.argtypes = [ctypes.c_char_p, ctypes.c_uint32, ctypes.c_uint32,
                                   ctypes.c_uint32, ctypes.c_void_p]
            cls.answer.restype = ctypes.c_bool

    def response(self, query, link=MAC, address=NEW):
        self.assertEqual(len(query), 56)
        self.assertEqual(query, d.signed(KEY, query[:24]))
        buf = ctypes.create_string_buffer(28)
        ok = self.answer(query, as_uint(link.interface.ip), as_uint(address),
                         as_uint(link.interface.netmask), buf)
        return d.signed(KEY, buf.raw) if ok else None

    def setUp(self):
        self.device = NEW
        self.sent = []
        self.queue = []
        self.link = MAC
        self.failure = None
        self.disabled = set()
        self.filter = lambda raw: [(raw, (str(self.device), d.PORT))]
        for target, value in [
            ("discovery.local_links", lambda names: iter([MAC, WIFI][:len(names)])),
            ("discovery.socket.socket", lambda *args: self),
            ("discovery.socket.if_nametoindex", lambda name: 1)
        ]:
            mock = patch(target, value)
            mock.start()
            self.addCleanup(mock.stop)

    def __enter__(self):
        return self

    def __exit__(self, *args):
        self.queue.clear()

    def setsockopt(self, level, opt, value):
        if level == socket.SOL_SOCKET and opt == socket.SO_BROADCAST:
            self.broadcast = bool(value)

    def bind(self, address):
        self.link = MAC if address[0] == str(MAC.interface.ip) else WIFI
        self.broadcast = False

    def settimeout(self, timeout):
        self.assertGreater(timeout, 0)

    def recvfrom(self, size):
        if not self.queue:
            raise socket.timeout()
        return self.queue.pop(0)

    def sendto(self, payload, destination):
        address, port = destination
        address = IPv4Address(address)
        self.assertEqual(port, d.PORT)
        self.sent.append((payload[:4], address))
        if payload == STATUS:
            self.assertFalse(self.broadcast)
            self.assertEqual(address, self.device)
            return
        self.assertEqual(payload[:4], b"DSQ1")
        if address == self.failure:
            raise OSError("No route to host")
        if not self.device or self.link in self.disabled or address not in (BCAST, self.device):
            return
        reply = self.response(payload, self.link, self.device)
        self.assertIsNotNone(reply)
        self.queue.extend(self.filter(reply))

    def test_lease_change_and_cached_unicast(self):
        client = d.Discovery(["en0"])
        self.assertEqual(client.send(KEY, STATUS), ("en0", NEW))
        self.device = OLD
        self.assertEqual(client.send(KEY, STATUS), ("en0", OLD))
        self.assertEqual(client.send(KEY, STATUS), ("en0", OLD))
        self.assertEqual(self.sent, [(b"DSQ1", BCAST), (b"DSH2", NEW),
                                     (b"DSQ1", NEW), (b"DSQ1", BCAST), (b"DSH2", OLD),
                                     (b"DSQ1", OLD), (b"DSH2", OLD)])

    def test_unreachable_hint_and_offline(self):
        self.failure = OLD
        client = d.Discovery(["en0"], OLD)
        self.assertEqual(client.send(KEY, STATUS), ("en0", NEW))
        self.device = None
        self.sent.clear()
        self.assertIsNone(client.send(KEY, STATUS))
        self.assertEqual(self.sent, [(b"DSQ1", NEW), (b"DSQ1", BCAST)])

    def test_other_interface(self):
        self.disabled.add(MAC)
        client = d.Discovery(["en0", "en1"])
        self.assertEqual(client.send(KEY, STATUS), ("en1", NEW))
        self.sent.clear()
        self.assertEqual(client.send(KEY, STATUS), ("en1", NEW))
        self.assertEqual(self.sent, [(b"DSQ1", NEW), (b"DSH2", NEW)])

    def test_invalid_replies_cannot_redirect_status(self):
        source = (str(NEW), d.PORT)
        stale = self.response(d.signed(KEY, b"DSQ1" + MAC.interface.ip.packed + bytes(16)))
        self.filter = lambda raw: [
            (stale, source), (raw[:-1], source), (raw + b"x", source),
            (raw, (str(OLD), d.PORT)), (raw, (str(NEW), d.PORT + 1)),
            (d.signed(b"other", raw[:28]), source),
            (d.signed(KEY, raw[:24] + IPv4Address("192.168.7.200").packed), ("192.168.7.200", d.PORT)),
        ]
        self.assertIsNone(d.Discovery(["en0"]).send(KEY, STATUS))
        self.assertEqual(self.sent, [(b"DSQ1", BCAST)])

    def test_firmware_rejects_wrong_source_or_subnet(self):
        request = d.signed(KEY, b"DSQ1" + MAC.interface.ip.packed + bytes(16))
        self.assertIsNone(self.response(request, WIFI))
        self.assertIsNone(self.response(request, MAC, IPv4Address("192.168.7.200")))
        self.assertIsNone(self.response(request, MAC, MAC.interface.ip))
        self.assertIsNone(self.response(d.signed(KEY, b"DSA1" + request[4:24])))


class InterfaceTest(unittest.TestCase):
    def test_current_mask_and_selected_private_interface(self):
        def entry(address, broadcast):
            return SimpleNamespace(family=socket.AF_INET, address=address,
                                   netmask="255.255.255.128", broadcast=broadcast)
        interfaces = {"en0": [entry("192.168.7.98", "192.168.7.127")],
                      "en1": [entry("192.168.7.111", "192.168.7.127")],
                      "vpn": [entry("10.1.1.3", None)],
                      "public": [entry("192.0.2.1", "192.0.2.127")]}
        with patch("discovery.psutil.net_if_addrs", return_value=interfaces):
            self.assertEqual(list(d.local_links(["en0", "en0", "vpn", "public"])), [MAC])


if __name__ == "__main__":
    unittest.main()
