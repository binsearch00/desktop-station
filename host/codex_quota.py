"""Read the signed-in desktop account's Codex quota without running a turn."""

import json
import math
import selectors
import subprocess
import time

WINDOW_MINUTES = (300, 10080)
EMPTY_QUOTA = (None, None)
REFRESH_SECONDS = 120
MAX_AGE_SECONDS = 600
REQUEST_TIMEOUT = 20


def parse_quota(result):
    # 以窗口分钟数识别五小时和每周额度，避免假设 primary 和 secondary 总按同样顺序出现。
    buckets = result.get("rateLimitsByLimitId")
    if isinstance(buckets, dict) and "codex" in buckets:
        bucket = buckets["codex"]
    else:
        bucket = result.get("rateLimits")
        if isinstance(bucket, dict) and bucket.get("limitId") not in (None, "codex"):
            return EMPTY_QUOTA
    if not isinstance(bucket, dict):
        return EMPTY_QUOTA

    windows = {}
    for name in ("primary", "secondary"):
        window = bucket.get(name)
        if not isinstance(window, dict):
            continue
        minutes = window.get("windowDurationMins")
        used = window.get("usedPercent")
        if type(minutes) is not int or minutes not in WINDOW_MINUTES:
            continue
        if type(used) not in (int, float) or (isinstance(used, float) and not math.isfinite(used)):
            continue
        resets_at = window.get("resetsAt")
        if type(resets_at) is not int or not 0 < resets_at <= 0xFFFFFFFF:
            resets_at = 0
        remaining = math.floor(100 - min(100, max(0, used)))
        windows[minutes] = (remaining, resets_at)
    return tuple(windows.get(minutes) for minutes in WINDOW_MINUTES)


def read_quota(executable):
    initialize = {"id": 1, "method": "initialize", "params": {
        "clientInfo": {"name": "desktop-station", "version": "1.0"},
    }}
    read = {"id": 2, "method": "account/rateLimits/read", "params": {"excludeResetCreditDetails": True}}
    with subprocess.Popen([str(executable), "app-server", "--listen", "stdio://"],
                          stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL) as process:
        try:
            process.stdin.write(json.dumps(initialize).encode() + b"\n")
            process.stdin.flush()
            # 子进程按行发送 JSON。一次读取可能截在半行中间，留到下一次再拼完整。
            deadline = time.monotonic() + REQUEST_TIMEOUT
            pending = b""
            with selectors.DefaultSelector() as selector:
                selector.register(process.stdout, selectors.EVENT_READ)
                while time.monotonic() < deadline and selector.select(max(0, deadline - time.monotonic())):
                    chunk = process.stdout.read1(65536)
                    if not chunk:
                        break
                    *lines, pending = (pending + chunk).split(b"\n")
                    for line in lines:
                        message = json.loads(line)
                        if not isinstance(message, dict):
                            continue
                        if message.get("id") == 1:
                            if not isinstance(message.get("result"), dict):
                                raise RuntimeError("Codex App Server initialization failed")
                            # Start the account request only after the server acknowledges initialization.
                            process.stdin.write(b'{"method":"initialized"}\n' + json.dumps(read).encode() + b"\n")
                            process.stdin.flush()
                        elif message.get("id") == 2:
                            result = message.get("result")
                            if not isinstance(result, dict):
                                raise RuntimeError("Codex quota request failed")
                            return parse_quota(result)
            raise RuntimeError("Codex quota response unavailable")
        finally:
            process.terminate()
            try:
                process.wait(timeout=3)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait()


class QuotaPoller:
    def __init__(self, executable):
        self.executable = executable
        self.sample = (None, EMPTY_QUOTA)

    def poll(self):
        while True:
            self.refresh()
            time.sleep(REFRESH_SECONDS)

    def refresh(self):
        try:
            quota = read_quota(self.executable)
            self.sample = (time.monotonic(), quota)
        except (OSError, RuntimeError, ValueError):
            print("Desktop Station could not refresh Codex quota", flush=True)

    def current(self):
        # 缓存年龄用单调时钟计算，API 给的重置点用实际 UTC 时间戳比较。
        fetched_at, quota = self.sample
        if fetched_at is None or time.monotonic() - fetched_at >= MAX_AGE_SECONDS:
            return EMPTY_QUOTA
        now = time.time()
        return tuple(window if window is None or window[1] == 0 or window[1] > now else None
                     for window in quota)
