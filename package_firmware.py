#!/usr/bin/env python3
"""Create flash and OTA packages from one ESP-IDF build."""
from datetime import datetime
import json
import os
from pathlib import Path
import shutil
import sys
import tempfile


ROOT = Path(__file__).resolve().parent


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


def publish(staging):
    names = ("flash_package", "ota_package")
    archives = ROOT / "archives"
    archives.mkdir(exist_ok=True)
    backup = Path(tempfile.mkdtemp(prefix=datetime.now().strftime("packages-%Y%m%d-%H%M%S-"), dir=archives))
    moved = []
    installed = []
    try:
        for name in names:
            target = ROOT / name
            if os.path.lexists(target):
                target.rename(backup / name)
                moved.append(name)
        for name in names:
            (staging / name).rename(ROOT / name)
            installed.append(name)
    except Exception:
        for name in reversed(installed):
            (ROOT / name).rename(staging / name)
        for name in reversed(moved):
            (backup / name).rename(ROOT / name)
        raise
    if moved:
        print(f"Previous packages preserved in: {backup}")
    else:
        backup.rmdir()


def main():
    if len(sys.argv) != 2:
        raise SystemExit("Usage: package_firmware.py BUILD_DIR")
    build = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory(prefix=".firmware-package.", dir=ROOT) as directory:
        staging = Path(directory)
        create_packages(build, staging)
        publish(staging)
    print(f"Flash package: {ROOT / 'flash_package'}")
    print(f"OTA package: {ROOT / 'ota_package'}")


if __name__ == "__main__":
    main()
