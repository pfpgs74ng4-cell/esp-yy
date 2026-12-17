"""Capture a Windows project command's console output under logs/."""

from datetime import datetime
import os
from pathlib import Path
import subprocess
import sys


def main():
    script = Path(sys.argv[1]).resolve()
    directory = script.parent / "logs"
    directory.mkdir(exist_ok=True)
    stamp = datetime.now().strftime("%Y%m%d-%H%M%S-%f")
    if script.stem == "serial-monitor":
        port = sys.argv[2] if len(sys.argv) == 3 else ""
        if not (port.upper().startswith("COM") and port[3:].isascii() and port[3:].isdigit()):
            print("Usage: serial-monitor.bat COM8", file=sys.stderr)
            return 2
        path = directory / f"putty-{port.upper()}-{stamp}-{os.getpid()}.log"
        print(f"Serial log: {path}", flush=True)
        subprocess.Popen(
            ["putty.exe", "-serial", port, "-sercfg", "115200,8,n,1,N", "-sessionlog", str(path)],
            stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
            close_fds=True,
        )
        return 0

    path = directory / f"{script.stem}-{stamp}-{os.getpid()}.log"
    print(f"Log: {path}", flush=True)
    env = os.environ.copy()
    env["YUANYUAN_LOGGING_SCRIPT"] = script.name
    env["PYTHONUNBUFFERED"] = "1"
    with path.open("xb") as log, subprocess.Popen(
        [str(script), *sys.argv[2:]], env=env,
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    ) as process:
        while chunk := process.stdout.read1(65536):
            log.write(chunk)
            log.flush()
            sys.stdout.buffer.write(chunk)
            sys.stdout.buffer.flush()
        return process.wait()


if __name__ == "__main__":
    try:
        sys.exit(main())
    except OSError as error:
        sys.exit(str(error))
