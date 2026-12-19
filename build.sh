#!/usr/bin/env bash
set -euo pipefail
esp_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)"
if [[ "${YUANYUAN_LOGGING_SCRIPT:-}" != "$(basename -- "$0")" ]]; then
    exec python3 "${esp_dir}/scripts/linux_log.py" "$0" "$@"
fi
export YUANYUAN_LOGGING_SCRIPT=""
project_dir="${esp_dir}/projects/yuanyuan"
build_dir="${project_dir}/build-yuanyuan-linux-unified"
build_marker="${build_dir}/linux-build.complete"
if [[ $# -gt 1 || ( $# -eq 1 && "$1" != "build" && "$1" != "clean" ) ]]; then
    echo "Usage: $0 [build|clean]" >&2
    exit 2
fi
if [[ "${1:-build}" == "clean" ]]; then
    if [[ -e "${build_dir}" || -L "${build_dir}" ]]; then
        if command -v gio >/dev/null 2>&1; then
            gio trash -- "${build_dir}"
            echo "Moved build directory to trash: ${build_dir}"
        else
            rm -rf -- "${build_dir}"
            echo "Removed build directory: ${build_dir}"
        fi
    else
        echo "Build directory does not exist: ${build_dir}"
    fi
    if [[ -f "${build_marker}" ]]; then
        rm -f -- "${build_marker}"
    fi
    exit 0
fi
rm -f -- "${build_marker}"
python3 "${esp_dir}/package_firmware.py" --clear
if [[ -f "${build_dir}/CMakeCache.txt" ]] &&
    ! grep -Fxq "CMAKE_HOME_DIRECTORY:INTERNAL=${esp_dir}/micropython/ports/esp32" "${build_dir}/CMakeCache.txt"; then
    echo "ERROR: Build cache belongs to another source directory. Run ./build.sh clean first." >&2
    exit 1
fi
source "${esp_dir}/env.sh"
python3 "${esp_dir}/setup_sources.py" check-micropython
cd "${esp_dir}/micropython/ports/esp32"
idf.py -D MICROPY_BOARD=YUANYUAN -D MICROPY_BOARD_DIR="${project_dir}/board" -B "${build_dir}" build
python "${esp_dir}/package_firmware.py" "${build_dir}"
mkdir -p "${build_dir}"
printf 'Linux build completed successfully.\n' > "${build_marker}"
printf 'Serial flashing resets OTA selection and migration can overwrite data; back up first.\n'
printf 'Flash with: cd %s/flash_package && ./flash.sh /dev/ttyUSB0\n' "${esp_dir}"


