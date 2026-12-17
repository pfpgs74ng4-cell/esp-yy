#!/usr/bin/env bash
set -euo pipefail
esp_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)"
project_dir="${esp_dir}/projects/yuanyuan"
build_dir="${project_dir}/build-yuanyuan-final"
package_dir="${esp_dir}/flash_package"
if [[ $# -gt 1 || ( $# -eq 1 && "$1" != "build" && "$1" != "clean" ) ]]; then
    echo "Usage: $0 [build|clean]" >&2
    exit 2
fi
if [[ "${1:-build}" == "clean" ]]; then
    if [[ -e "${build_dir}" || -L "${build_dir}" ]]; then
        gio trash -- "${build_dir}"
        echo "Moved build directory to trash: ${build_dir}"
    else
        echo "Build directory does not exist: ${build_dir}"
    fi
    exit 0
fi
if [[ -f "${build_dir}/CMakeCache.txt" ]] &&
    ! grep -Fxq "CMAKE_HOME_DIRECTORY:INTERNAL=${esp_dir}/micropython/ports/esp32" "${build_dir}/CMakeCache.txt"; then
    echo "ERROR: Build cache belongs to another source directory. Run ./build.sh clean first." >&2
    exit 1
fi
source "${esp_dir}/env.sh"
python3 "${esp_dir}/setup_sources.py" check-micropython
cd "${esp_dir}/micropython/ports/esp32"
idf.py -D MICROPY_BOARD=YUANYUAN -D MICROPY_BOARD_DIR="${project_dir}/board" -B "${build_dir}" build
staging="$(mktemp -d "${esp_dir}/.flash_package.XXXXXXXX")"
trap 'if [[ -n "${staging:-}" && -d "${staging}" ]]; then gio trash "${staging}"; fi' EXIT
python "${esp_dir}/package_firmware.py" "${build_dir}" "${staging}"
cp "${esp_dir}/flash.sh" "${staging}/flash.sh"
chmod +x "${staging}/flash.sh"
if [[ -e "${package_dir}" ]]; then
    gio trash "${package_dir}"
fi
mv "${staging}" "${package_dir}"
staging=""
printf '\nFlash package: %s\n' "${package_dir}"
printf 'Flash with: %s/flash.sh /dev/ttyUSB0\n' "${package_dir}"
