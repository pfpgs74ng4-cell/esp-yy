#!/usr/bin/env bash
set -euo pipefail
esp_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)"
command -v git >/dev/null || { echo "ERROR: Git is required." >&2; exit 1; }
command -v python3 >/dev/null || { echo "ERROR: Python 3 is required." >&2; exit 1; }
if ! command -v minicom >/dev/null 2>&1; then
    if command -v apt-get >/dev/null 2>&1; then
        echo "Installing minicom..."
        if [[ $(id -u) -eq 0 ]]; then
            apt-get update
            apt-get install -y minicom
        elif command -v sudo >/dev/null 2>&1; then
            sudo -A apt-get update
            sudo -A apt-get install -y minicom
        else
            echo "ERROR: sudo is required to install minicom." >&2
            exit 1
        fi
    else
        echo "ERROR: minicom is required. Install it with your Linux package manager." >&2
        exit 1
    fi
fi
python3 "${esp_dir}/setup_sources.py"
idf_dir="$(python3 "${esp_dir}/setup_sources.py" idf-dir)"
export IDF_TOOLS_PATH="${esp_dir}/tools"
"${idf_dir}/install.sh" esp32s3
echo "Linux setup complete. Run ./build.sh to build the firmware."
