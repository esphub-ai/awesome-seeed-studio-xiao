#!/usr/bin/env bash
set -euo pipefail

project_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
pin=e3ad271244c1f2e01f4df6e81c2bab346e95d1b1
hash=ae68dadb662a7f9a48a1d856e5e7be2bd185c49c21aed75a93038adb96bd222a
curl -fsSL "https://codeload.github.com/tnm/zclaw/tar.gz/$pin" -o "$tmp/zclaw.tar.gz"
python3 - "$tmp/zclaw.tar.gz" "$hash" <<'PY'
import hashlib
import sys
with open(sys.argv[1], "rb") as archive:
    if hashlib.sha256(archive.read()).hexdigest() != sys.argv[2]:
        sys.exit("Upstream archive SHA256 mismatch")
PY
tar -xzf "$tmp/zclaw.tar.gz" -C "$tmp"
cd "$tmp/zclaw-$pin"
git apply --no-index --whitespace=nowarn "$project_dir/zclaw_upstream/esphub.patch"
ESPHUB_ZCLAW_PROVISION_HELPER="$project_dir/provision_serial.py" bash scripts/provision.sh "$@"
