#!/usr/bin/env python3
"""Create flash and OTA packages from one ESP-IDF build."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time


ROOT = Path(__file__).resolve().parent
PACKAGE_NAMES = ("flash_package", "ota_package")


def create_packages(build, staging):
    flash = staging / "flash_package"
    ota = staging / "ota_package"
    flash.mkdir()
    ota.mkdir()
    metadata = json.loads((build / "flasher_args.json").read_text())
    if metadata["extra_esptool_args"]["chip"] != "esp32s3":
        raise ValueError("Unexpected target chip in flasher_args.json")
    options = metadata["write_flash_args"]
    if not isinstance(options, list) or not all(
        isinstance(s, str) and s and not any(c.isspace() for c in s)
        for s in options
    ):
        raise ValueError("Invalid flash options")
    app_file = metadata["app"]["file"]
    files = metadata["flash_files"]
    offsets = {int(offset, 16): name for offset, name in files.items()}
    if offsets.get(0x20000) != app_file or 0x10000 not in offsets:
        raise ValueError("Build does not have the expected A/B flash layout")

    lines = [" ".join(options)]
    for offset, filename in files.items():
        relative = Path(filename)
        if relative.is_absolute() or ".." in relative.parts or any(c.isspace() for c in filename):
            raise ValueError(f"Unsafe image path: {filename}")
        if not offset.startswith("0x") or int(offset, 16) < 0:
            raise ValueError(f"Invalid image offset: {offset}")
        src = (build / relative).resolve()
        if not src.is_relative_to(build) or not src.is_file():
            raise ValueError(f"Image missing or outside build directory: {filename}")
        packaged = Path("yuanyuan.bin") if filename == app_file else relative
        dest = flash / packaged
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(src, dest)
        lines.append(f"{offset} {packaged.as_posix()}")
        files[offset] = packaged.as_posix()
    (flash / "flash_args").write_text("\n".join(lines) + "\n")
    metadata["app"]["file"] = "yuanyuan.bin"
    (flash / "flasher_args.json").write_text(json.dumps(metadata, indent=4) + "\n")
    shutil.copy2(flash / "yuanyuan.bin", ota / "yuanyuan.bin")
    for name in ("flash.sh", "flash.bat", "serial-monitor.sh", "serial-monitor.bat",
                 "linux_log.py", "windows_log.py"):
        shutil.copy2(ROOT / "scripts" / name, flash / name)
    (flash / "firmware-package.complete").write_text("A/B firmware package\n")


def close_package_putty(package):
    # The packaged serial launcher includes its absolute session log path.
    env = {**os.environ, "YUANYUAN_PACKAGE_DIR": str(package)}
    command = r"""
$separator = [IO.Path]::DirectorySeparatorChar
$packagePath = $env:YUANYUAN_PACKAGE_DIR.TrimEnd($separator) + $separator
Get-CimInstance Win32_Process -Filter "Name = 'putty.exe'" | ForEach-Object {
    if ($_.CommandLine -and $_.CommandLine.IndexOf($packagePath, [StringComparison]::OrdinalIgnoreCase) -ge 0) {
        Write-Output "Closing package PuTTY session (PID $($_.ProcessId))."
        $process = Get-Process -Id $_.ProcessId -ErrorAction SilentlyContinue
        if ($process -and $process.ProcessName -eq 'putty') {
            $process.Kill()
            if (-not $process.WaitForExit(5000)) {
                Write-Warning "PuTTY PID $($_.ProcessId) is still exiting."
            }
        }
    }
}
"""
    try:
        subprocess.run(["powershell.exe", "-NoProfile", "-NonInteractive", "-Command", command],
                       env=env, check=True, timeout=15)
    except (OSError, subprocess.SubprocessError) as error:
        print(f"Could not close package PuTTY automatically: {error}", file=sys.stderr)


def remove_package(path):
    if not os.path.lexists(path):
        return
    if path.is_symlink() or path.resolve() != path or not path.is_dir():
        raise ValueError(f"Expected a package directory directly inside the project: {path}")
    try:
        shutil.rmtree(path)
    except PermissionError:
        if os.name != "nt":
            raise
        close_package_putty(path)
        deadline = time.monotonic() + 5
        while path.exists():
            try:
                shutil.rmtree(path)
                return
            except PermissionError:
                if time.monotonic() >= deadline:
                    raise
                time.sleep(0.25)


def clear_packages():
    for name in PACKAGE_NAMES:
        path = ROOT / name
        try:
            remove_package(path)
        except (OSError, ValueError) as error:
            winerror = getattr(error, "winerror", None)
            detail = f"WinError {winerror}: {error.filename}" if winerror else str(error)
            raise SystemExit(
                f"ERROR: Could not remove {path}. Close programs using the package "
                f"and leave the package directory in any terminal, then retry. ({detail})"
            ) from error


def publish(staging):
    for name in PACKAGE_NAMES:
        if os.path.lexists(ROOT / name):
            raise RuntimeError(f"Package appeared during the build: {ROOT / name}")
    installed = []
    try:
        for name in PACKAGE_NAMES:
            (staging / name).rename(ROOT / name)
            installed.append(name)
    except Exception:
        for name in reversed(installed):
            (ROOT / name).rename(staging / name)
        raise


def main():
    if sys.argv[1:] == ["--clear"]:
        clear_packages()
        return
    if len(sys.argv) != 2:
        raise SystemExit("Usage: package_firmware.py BUILD_DIR | --clear")
    build = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory(prefix=".firmware-package.", dir=ROOT) as directory:
        staging = Path(directory)
        create_packages(build, staging)
        publish(staging)
    print(f"Flash package: {ROOT / 'flash_package'}")
    print(f"OTA package: {ROOT / 'ota_package'}")


if __name__ == "__main__":
    main()
