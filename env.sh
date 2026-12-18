#!/usr/bin/env bash
# Source this file in a shell used for the Yuanyuan project.
if [[ "${BASH_SOURCE[0]}" == "$0" ]]; then
    echo 'Use: source ./env.sh' >&2
    exit 1
fi
_yuanyuan_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)"
export IDF_TOOLS_PATH="${_yuanyuan_dir}/tools"
if ! _yuanyuan_idf="$(python3 "${_yuanyuan_dir}/setup_sources.py" idf-dir)"; then
    unset _yuanyuan_dir _yuanyuan_idf
    return 1
fi
if [[ ! -f "${_yuanyuan_idf}/export.sh" ]]; then
    echo "ESP-IDF not found: ${_yuanyuan_idf}" >&2
    unset _yuanyuan_dir _yuanyuan_idf
    return 1
fi
# IDF's export script handles deactivating an already-active IDF environment.
source "${_yuanyuan_idf}/export.sh"
_yuanyuan_status=$?
unset _yuanyuan_dir _yuanyuan_idf
return "${_yuanyuan_status}"
