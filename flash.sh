#!/usr/bin/env bash
set -euo pipefail
if [[ $# -ne 1 ]]; then
    echo "Usage: $0 /dev/ttyACM0  (or /dev/ttyUSB0)" >&2
    exit 2
fi
script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)"
if [[ -f "${script_dir}/env.sh" ]]; then
    esp_dir="${script_dir}"
elif [[ "$(basename -- "${script_dir}")" == "flash_package" ]]; then
    esp_dir="$(cd -- "${script_dir}/.." && pwd -P)"
else
    echo "ERROR: Cannot find the project environment." >&2
    exit 1
fi
package_dir="${esp_dir}/flash_package"
source "${esp_dir}/env.sh"
cd "${package_dir}"
exec python -m esptool --chip esp32s3 --port "$1" --baud 460800 --before default_reset --after hard_reset write_flash @flash_args
