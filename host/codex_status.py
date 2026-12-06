"""Translate project-scoped Codex hooks into a small local status record."""

from enum import IntEnum
import hashlib
import json
import os
from pathlib import Path
import re
import sys
import tempfile
import time

STATE_DIR = Path(__file__).resolve().parents[1] / "work/v0.3/codex-events"


# 这些整数会随 UDP 心跳发给 D1S，需与 host_status.h 的枚举保持一致。
class CodexState(IntEnum):
    UNKNOWN = 0
    IDLE = 1
    RUNNING = 2
    APPROVAL = 3
    COMPLETED = 4
    INTERRUPTED = 5
    TOOL_ERROR = 6
    RUNNING_QUIET = 7


EVENTS = {
    "SessionStart": CodexState.IDLE,
    "UserPromptSubmit": CodexState.RUNNING,
    "PreToolUse": CodexState.RUNNING,
    "PermissionRequest": CodexState.APPROVAL,
    "PostToolUse": CodexState.RUNNING,
    "Stop": CodexState.COMPLETED,
    "Interrupt": CodexState.INTERRUPTED,
    "SessionEnd": CodexState.IDLE,
}
MAX_AGE = {
    CodexState.IDLE: 120,
    CodexState.RUNNING: 600,
    CodexState.APPROVAL: 3600,
    CodexState.COMPLETED: 120,
    CodexState.INTERRUPTED: 120,
    CodexState.TOOL_ERROR: 120,
}
MAX_QUIET_RUN_AGE = 24 * 60 * 60


def tool_reported_error(payload):
    response = payload.get("tool_response")
    if isinstance(response, dict):
        return response.get("isError") is True or (
            type(response.get("exit_code")) is int and response["exit_code"] != 0
        )
    if payload.get("tool_name") == "Bash" and isinstance(response, str):
        # Check the tool wrapper metadata ahead of its stdout/stderr.
        header = response.split("\nOutput:", 1)[0].split("\nFinal output:", 1)[0]
        match = re.search(r"^Process exited with code (-?\d+)\s*$", header, re.MULTILINE)
        return match is not None and int(match[1]) != 0
    return False


def record_hook(payload, directory=STATE_DIR):
    if not isinstance(payload, dict):
        return
    event = payload.get("hook_event_name")
    session = payload.get("session_id")
    state = EVENTS.get(event) if isinstance(event, str) else None
    if state is None or not isinstance(session, str) or not session:
        return
    if event == "PostToolUse" and tool_reported_error(payload):
        state = CodexState.TOOL_ERROR
    directory.mkdir(mode=0o700, parents=True, exist_ok=True)
    # 每个会话留一份最近状态。临时文件写好再替换，发送器不会读到半份 JSON。
    filename = hashlib.sha256(session.encode()).hexdigest() + ".json"
    with tempfile.NamedTemporaryFile(mode="w", dir=directory, delete=False) as file:
        temporary = Path(file.name)
        try:
            json.dump({"state": int(state), "recorded_at": time.time()}, file)
            file.close()
            os.replace(temporary, directory / filename)
        finally:
            temporary.unlink(missing_ok=True)


def summarize(directory=STATE_DIR, now=None):
    # 首页只有一条 Codex 状态。待审批优先于活跃任务，其次取最新事件，最后才显示长时间无活动的任务。
    now = time.time() if now is None else now
    recent = []
    quiet_run = False
    for file in directory.glob("*.json"):
        try:
            record = json.loads(file.read_text())
            state = CodexState(record["state"])
            timestamp = float(record["recorded_at"])
        except (OSError, ValueError, TypeError, KeyError):
            continue
        age = now - timestamp
        if 0 <= age <= MAX_AGE.get(state, -1):
            recent.append((state, timestamp))
        elif state == CodexState.RUNNING and MAX_AGE[state] < age <= MAX_QUIET_RUN_AGE:
            quiet_run = True

    for prominent in (CodexState.APPROVAL, CodexState.RUNNING):
        if any(state == prominent for state, _ in recent):
            return prominent
    fallback = CodexState.RUNNING_QUIET if quiet_run else CodexState.UNKNOWN
    return max(recent, key=lambda item: item[1], default=(fallback, 0))[0]


if __name__ == "__main__":
    # Hooks observe activity only. No output changes a tool or approval decision.
    try:
        record_hook(json.load(sys.stdin))
    except (OSError, UnicodeError, ValueError):
        pass
    print("{}")
