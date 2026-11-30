#!/usr/bin/env bash
set -euo pipefail
project=$(cd "$(dirname "$0")/.." && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cmake -S "$project/simulation" -B "$work/build"
cmake --build "$work/build"
"$work/build/capture" > "$work/index.html" 2> "$project/simulation/capture.log"
"${CHROMIUM:-chromium}" --headless --no-sandbox --disable-gpu --no-proxy-server \
    --user-data-dir="$work/chromium" --hide-scrollbars --window-size=1024,1100 \
    --screenshot="$project/images/cover.png" "file://$work/index.html"
