#!/usr/bin/env bash
set -euo pipefail
esp_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)"
if [[ "${YUANYUAN_LOGGING_SCRIPT:-}" != "$(basename -- "$0")" ]]; then
    exec python3 "${esp_dir}/linux_log.py" "$0" "$@"
fi
export YUANYUAN_LOGGING_SCRIPT=""
project_dir="${esp_dir}/projects/yuanyuan"
build_dir="${project_dir}/build-yuanyuan-final"
package_dir="${esp_dir}/flash_package"
build_marker="${build_dir}/linux-build.complete"
if [[ $# -gt 1 || ( $# -eq 1 && "$1" != "build" && "$1" != "clean" && "$1" != "ota" ) ]]; then
    echo "Usage: $0 [build|clean|ota]" >&2
    exit 2
fi
variant_args=()
if [[ "${1:-build}" == "ota" ]]; then
    build_dir="${project_dir}/build-yuanyuan-ota"
    package_dir="${esp_dir}/flash_package_ota"
    build_marker="${build_dir}/linux-build.complete"
    variant_args=(-D MICROPY_BOARD_VARIANT=OTA)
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
if [[ -f "${build_dir}/CMakeCache.txt" ]] &&
    ! grep -Fxq "CMAKE_HOME_DIRECTORY:INTERNAL=${esp_dir}/micropython/ports/esp32" "${build_dir}/CMakeCache.txt"; then
    echo "ERROR: Build cache belongs to another source directory. Run ./build.sh clean first." >&2
    exit 1
fi
source "${esp_dir}/env.sh"
python3 "${esp_dir}/setup_sources.py" check-micropython
cd "${esp_dir}/micropython/ports/esp32"
idf.py -D MICROPY_BOARD=YUANYUAN -D MICROPY_BOARD_DIR="${project_dir}/board" "${variant_args[@]}" -B "${build_dir}" build
staging="$(mktemp -d "${esp_dir}/.flash_package.XXXXXXXX")"
trap 'if [[ -n "${staging:-}" && -d "${staging}" ]]; then gio trash "${staging}"; fi' EXIT
python "${esp_dir}/package_firmware.py" "${build_dir}" "${staging}"
cp "${esp_dir}/flash.sh" "${staging}/flash.sh"
chmod +x "${staging}/flash.sh"
cp "${esp_dir}/serial-monitor.sh" "${staging}/serial-monitor.sh"
cp "${esp_dir}/linux_log.py" "${staging}/linux_log.py"
chmod +x "${staging}/serial-monitor.sh"
printf 'Linux build completed successfully.\n' > "${staging}/linux-build.complete"
if [[ "${1:-build}" == "ota" ]]; then
    printf 'OTA partition migration can overwrite existing data.\n' > "${staging}/ota-migration-required"
fi
if [[ -e "${package_dir}" ]]; then
    if command -v gio >/dev/null 2>&1; then
        gio trash "${package_dir}"
    else
        rm -rf -- "${package_dir}"
    fi
fi
mv "${staging}" "${package_dir}"
staging=""
mkdir -p "${build_dir}"
printf 'Linux build completed successfully.\n' > "${build_marker}"
printf '\nFlash package: %s\n' "${package_dir}"
if [[ "${1:-build}" == "ota" ]]; then
    printf 'OTA partition migration can overwrite existing data; back up the device before flashing.\n'
    printf 'Flash with: %s/flash.sh /dev/ttyUSB0 --confirm-ota-migration\n' "${package_dir}"
else
    printf 'Flash with: %s/flash.sh /dev/ttyUSB0\n' "${package_dir}"
fi

