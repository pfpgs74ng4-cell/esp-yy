#!/usr/bin/env bash
set -euo pipefail
script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)"
if [[ $# -lt 1 || $# -gt 2 || ( $# -eq 2 && "$2" != "--confirm-ota-migration" ) ]]; then
    echo "Usage: $0 /dev/ttyACM0 [--confirm-ota-migration]" >&2
    exit 2
fi
if [[ -f "${script_dir}/env.sh" ]]; then
    esp_dir="${script_dir}"
    package_dir="${esp_dir}/flash_package"
elif [[ -f "${script_dir}/flash_args" ]]; then
    esp_dir="$(cd -- "${script_dir}/.." && pwd -P)"
    package_dir="${script_dir}"
else
    echo "ERROR: Cannot find the project environment." >&2
    exit 1
fi
if [[ "${YUANYUAN_LOGGING_SCRIPT:-}" != "$(basename -- "$0")" ]]; then
    python3 "${script_dir}/linux_log.py" "$0" "$@"
    exec "${script_dir}/serial-monitor.sh" "$1"
fi
export YUANYUAN_LOGGING_SCRIPT=""
if [[ ! -f "${package_dir}/linux-build.complete" || ! -f "${package_dir}/flash_args" ]]; then
    echo "ERROR: No successful Linux build package found. Run ./build.sh first." >&2
    exit 1
fi
if [[ -f "${package_dir}/ota-migration-required" && "${2:-}" != "--confirm-ota-migration" ]]; then
    echo "ERROR: OTA partition migration can overwrite device data. Back up first and use --confirm-ota-migration." >&2
    exit 1
fi
if [[ -f "${esp_dir}/env.sh" ]]; then
    source "${esp_dir}/env.sh"
    flash_python=python
else
    flash_python=python3
    if ! "${flash_python}" -c 'import esptool' >/dev/null 2>&1; then
        echo "ERROR: Python esptool is required to flash this package." >&2
        exit 1
    fi
fi
cd "${package_dir}"
"${flash_python}" -m esptool --chip esp32s3 --port "$1" --baud 460800 --before default_reset --after hard_reset write_flash @flash_args
printf '\nFlash complete: %s\n' "$1"
