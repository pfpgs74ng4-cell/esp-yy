#!/usr/bin/env bash
set -euo pipefail
esp_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)"
command -v git >/dev/null || { echo "ERROR: Git is required." >&2; exit 1; }
command -v python3 >/dev/null || { echo "ERROR: Python 3 is required." >&2; exit 1; }
python3 "${esp_dir}/setup_sources.py"
idf_dir="$(python3 "${esp_dir}/setup_sources.py" idf-dir)"
export IDF_TOOLS_PATH="${esp_dir}/tools"
"${idf_dir}/install.sh" esp32s3
echo "Linux setup complete. Run ./build.sh to build the firmware."
