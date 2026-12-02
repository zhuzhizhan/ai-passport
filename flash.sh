#!/usr/bin/env bash
set -euo pipefail

PORT="${1:-${ESP_PORT:-/dev/ttyACM0}}"

if ! command -v idf.py >/dev/null 2>&1; then
    if [[ -n "${IDF_PATH:-}" && -f "${IDF_PATH}/export.sh" ]]; then
        . "${IDF_PATH}/export.sh"
    elif [[ -f "${HOME}/esp/esp-idf-v5.5.3/export.sh" ]]; then
        . "${HOME}/esp/esp-idf-v5.5.3/export.sh"
    else
        echo "ESP-IDF not found. Activate ESP-IDF 5.5.3 or set IDF_PATH." >&2
        exit 1
    fi
fi

idf.py -p "${PORT}" app-flash
