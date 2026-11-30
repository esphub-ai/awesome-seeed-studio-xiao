#!/usr/bin/env bash
set -euo pipefail
project="$(cd "$(dirname "$0")/.." && pwd)"
scratch="$(mktemp -d)"
trap 'rm -rf "$scratch"' EXIT

# Use the exact prebuilt asset that the upstream ESP-IDF component embeds.
cmake_file="$project/upstream/CMakeLists.txt"
url="$(awk '$1=="URL" {print $2; exit}' "$cmake_file")"
sha="$(awk '$1=="URL_HASH" {sub(/^SHA256=/,"",$2);print $2;exit}' "$cmake_file")"
curl --fail --silent --show-error --location "$url" -o "$scratch/esp-claw.tar.gz"
echo "$sha  $scratch/esp-claw.tar.gz" | sha256sum --check --status
asset=application/edge_agent/components/http_server/frontend_source/dist/index.html.gz
tar --extract --gzip --to-stdout --file "$scratch/esp-claw.tar.gz" --wildcards "*/$asset" >"$scratch/index.html.gz"
gzip -t "$scratch/index.html.gz"
npm install --prefix "$scratch" --no-audit --no-fund --silent playwright-core@1.56.1
cp "$project/simulation/capture.mjs" "$scratch/"
node "$scratch/capture.mjs" "$scratch/index.html.gz" "$project/images" "$(command -v "${CHROMIUM:-chromium}")"
