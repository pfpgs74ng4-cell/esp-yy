#!/usr/bin/env bash
set -euo pipefail
esp_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)"
exec python3 "${esp_dir}/archieve.py" "$@"
