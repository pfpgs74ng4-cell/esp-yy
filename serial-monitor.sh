#!/usr/bin/env bash
set -euo pipefail

if [[ $# -ne 1 ]]; then
    echo "Usage: $0 /dev/ttyACM0" >&2
    exit 2
fi

script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)"
esp_dir="${script_dir}"
if [[ "$(basename -- "${script_dir}")" == "flash_package" && -f "${script_dir}/../env.sh" ]]; then
    esp_dir="$(cd -- "${script_dir}/.." && pwd -P)"
fi
if ! command -v minicom >/dev/null 2>&1; then
    echo "ERROR: minicom is not installed. Run ./setup.sh first." >&2
    exit 1
fi
log_dir="${esp_dir}/logs"
mkdir -p "${log_dir}"
stamp="$(date '+%Y%m%d-%H%M%S-%N')"
capture="${log_dir}/serial-${1##*/}-${stamp}-$$.log"
echo "Serial log: ${capture}"
exec minicom -D "$1" -b 115200 -C "${capture}"

