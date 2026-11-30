import binascii
import json
import os
import re
from pathlib import Path
import selectors
import struct
import subprocess
import sys
import tempfile
import time

SENTINEL = b"esphub-shared-nvs-test"
TEST_TOKEN = b"qemu-non-secret-test-key"


def prepare_flash(build, flash):
    with tempfile.TemporaryDirectory() as temp:
        csv = Path(temp) / "nvs.csv"
        nvs = Path(temp) / "nvs.bin"
        csv.write_text(
            "key,type,encoding,value\neh,namespace,,\n"
            f"test_marker,data,string,{SENTINEL.decode()}\n"
        )
        gen = Path(os.environ["IDF_PATH"]) / "components/nvs_flash/nvs_partition_generator/nvs_partition_gen.py"
        subprocess.run([sys.executable, gen, "generate", csv, nvs, "0x6000"], check=True)
        image = bytearray(b"\xff" * 0x400000)
        binaries = {
            0x0000: build / "bootloader/bootloader.bin",
            0x8000: build / "partition_table/partition-table.bin",
            0x9000: nvs,
            0x220000: build / "zclaw.bin",
        }
        for offset, binary in binaries.items():
            data = binary.read_bytes()
            image[offset:offset + len(data)] = data

        # Select ota_2 using the SDK bootloader's OTA selection format.
        seq = struct.pack("<I", 3)
        crc = binascii.crc32(seq, 0xFFFFFFFF)
        struct.pack_into("<I20xII", image, 0xF000, 3, 2, crc)
        flash.write_bytes(image)


def capture(flash, log_path):
    command = [
        "qemu-system-riscv32", "-M", "esp32c3", "-nographic", "-monitor", "none",
        "-serial", "stdio", "-drive", f"file={flash},if=mtd,format=raw",
    ]
    with subprocess.Popen(
        command, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT
    ) as guest, selectors.DefaultSelector() as ready, log_path.open("wb") as log:
        ready.register(guest.stdout, selectors.EVENT_READ)
        pending = bytearray()

        def expect(marker, data=None):
            if data is not None:
                guest.stdin.write(data + b"\n")
                guest.stdin.flush()
            deadline = time.monotonic() + 20
            while True:
                match = pending.find(marker)
                if match != -1:
                    del pending[:match + len(marker)]
                    return
                remaining = deadline - time.monotonic()
                if remaining <= 0 or not ready.select(remaining):
                    raise RuntimeError(f"Timed out waiting for {marker!r} in {log_path}")
                block = os.read(guest.stdout.fileno(), 4096)
                if not block:
                    raise RuntimeError(f"QEMU exited waiting for {marker!r} in {log_path}")
                log.write(block)
                log.flush()
                pending.extend(block)

        try:
            expect(b"  zclaw v")
            expect(b"Local serial commands remain available")
            expect(b"Diag: uptime=", b"/diag")
            expect("Pin 4 → HIGH".encode(), b"/gpio 4 on")
            expect("Pin 4 → LOW".encode(), b"/gpio 4 off")
            expect(b"WiFi status: provisioned=no", b"/wifi status")
            expect(b"ZCLAW_PROVISION_ERROR", b'\x1e{"eh":"reject"}')
            settings = {
                "wifi_ssid": "qemu-example",
                "wifi_pass": "",
                "llm_backend": "openai",
                "api_key": TEST_TOKEN.decode(),
            }
            expect(b"ZCLAW_PROVISION_OK", b"\x1e" + json.dumps(settings).encode())
            expect(b"WiFi status: provisioned=yes", b"/wifi status")
            expect(b"Factory reset: erased zclaw settings", b"/factory-reset confirm")
            expect(b"Local serial commands remain available")
            expect(b"WiFi status: provisioned=no", b"/wifi status")
        finally:
            guest.terminate()
            guest.wait(timeout=5)

    assert SENTINEL in flash.read_bytes()[0x9000:0xF000], "Shared NVS marker was erased"
    assert TEST_TOKEN not in log_path.read_bytes(), "Serial stream echoed the test key"


if __name__ == "__main__":
    build, log_path = map(Path, sys.argv[1:])
    with tempfile.TemporaryDirectory() as temp:
        flash = Path(temp) / "flash.bin"
        prepare_flash(build, flash)
        capture(flash, log_path)

    serial = re.sub(r"\x1b\[[0-9;]*m", "", log_path.read_text(errors="replace"))
    log_path.write_text("\n".join(line.rstrip() for line in serial.splitlines()).strip() + "\n")
