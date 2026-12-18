"""Capture a Linux project command's console output under logs/."""

from datetime import datetime
import os
from pathlib import Path
import subprocess
import sys


def main():
    if len(sys.argv) < 2:
        print("Usage: linux_log.py SCRIPT [ARG ...]", file=sys.stderr)
        return 2

    script = Path(sys.argv[1]).resolve()
    root = script.parent
    logs = root / "logs"
    logs.mkdir(exist_ok=True)
    stamp = datetime.now().strftime("%Y%m%d-%H%M%S-%f")
    args = sys.argv[2:]

    path = logs / f"{script.stem}-{stamp}-{os.getpid()}.log"
    print(f"Log: {path}", flush=True)
    env = os.environ.copy()
    env["YUANYUAN_LOGGING_SCRIPT"] = script.name
    env["PYTHONUNBUFFERED"] = "1"
    with path.open("xb") as log, subprocess.Popen(
        [str(script), *args],
        env=env,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
    ) as process:
        while True:
            chunk = process.stdout.read1(65536)
            if not chunk:
                break
            log.write(chunk)
            log.flush()
            sys.stdout.buffer.write(chunk)
            sys.stdout.buffer.flush()
        return process.wait()


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except OSError as error:
        print(f"ERROR: {error}", file=sys.stderr)
        raise SystemExit(1)
