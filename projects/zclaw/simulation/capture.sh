#!/usr/bin/env bash
set -euo pipefail

sim_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
export EH_PROJECT_DIR="$(dirname "$sim_dir")"
repo="$(cd "$sim_dir/../../.." && pwd)"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

# Use the release's partition table and the common EspHub app wrapper.
cp -R "$repo/common/app" "$work/project"
cp "$EH_PROJECT_DIR/idf_component.yml" "$work/project/main/"
{
    echo
    cat "$EH_PROJECT_DIR/sdkconfig.defaults"
    echo 'CONFIG_ZCLAW_CHANNEL_UART=y'
    echo 'CONFIG_ZCLAW_QEMU_SKIP_BOOT_BUTTON=y'
    echo 'CONFIG_ESPTOOLPY_FLASHSIZE_4MB=y'
    echo "CONFIG_PARTITION_TABLE_CUSTOM_FILENAME=\"$repo/common/partitions/4mb.csv\""
} >> "$work/project/sdkconfig.defaults"

export IDF_TARGET=esp32c3
idf.py -C "$work/project" -B "$work/build" -DEH_PROJECT_DIR="$EH_PROJECT_DIR" \
    -DEH_SDK_TAG="$(cat "$repo/sdk.version")" -DEH_APP_NAME=zclaw -DPROJECT_VER=1.0.0 build

python3 "$sim_dir/capture.py" "$work/build" "$sim_dir/serial.log"
python3 "$sim_dir/render.py" "$sim_dir/serial.log" "$EH_PROJECT_DIR/images"
