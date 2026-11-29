#!/bin/sh
set -e
cd "$(dirname "$0")/.."

TOKEN=$(sed -n 's/^CONFIG_AMBILIGHT_OTA_TOKEN="\(.*\)"/\1/p' sdkconfig.secrets)
HOST=${1:-ambilight.local}
PORT=3232

idf.py build
curl --fail --max-time 120 --data-binary @build/esp32_ambilight.bin \
     -H "Content-Type: application/octet-stream" \
     -H "X-Ota-Token: $TOKEN" \
     "http://$HOST:$PORT/ota"