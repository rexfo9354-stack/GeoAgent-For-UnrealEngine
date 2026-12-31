"""本地 Shell 命令执行（Windows cmd / Unix sh）。"""

from __future__ import annotations

import subprocess
import sys
from pathlib import Path
from typing import Any

_MAX_OUTPUT_CHARS = 16_000


def run_shell_command(command: str, cwd: str | Path, timeout: float) -> dict[str, Any]:
    command = command.strip()
    if not command:
        return {"ok": False, "error": "命令不能为空"}

    workdir = Path(cwd).resolve()
    if not workdir.is_dir():
        return {"ok": False, "error": f"工作目录不存在: {workdir}"}

    try:
        if sys.platform == "win32":
            completed = subprocess.run(
                ["cmd.exe", "/c", command],
                cwd=str(workdir),
                capture_output=True,
                text=True,
                timeout=timeout,
                encoding="utf-8",
                errors="replace",
            )
        else:
            completed = subprocess.run(
                command,
                shell=True,
                cwd=str(workdir),
                capture_output=True,
                text=True,
                timeout=timeout,
                encoding="utf-8",
                errors="replace",
            )
    except subprocess.TimeoutExpired:
        return {
            "ok": False,
            "command": command,
            "error": f"命令超时（>{timeout}s）",
            "exit_code": -1,
        }
    except OSError as exc:
        return {"ok": False, "command": command, "error": str(exc), "exit_code": -1}

    stdout = (completed.stdout or "")[-_MAX_OUTPUT_CHARS:]
    stderr = (completed.stderr or "")[-_MAX_OUTPUT_CHARS:]

    return {
        "ok": completed.returncode == 0,
        "command": command,
        "exit_code": completed.returncode,
        "stdout": stdout,
        "stderr": stderr,
        "cwd": str(workdir),
    }
