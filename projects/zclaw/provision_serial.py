import csv
import json
import sys
import time

import serial


def main():
    settings = {
        row["key"]: row["value"]
        for row in csv.DictReader(sys.stdin)
        if row["type"] == "data"
    }
    payload = json.dumps(settings, ensure_ascii=False, separators=(",", ":")).encode()
    if len(payload) >= 3072:
        sys.exit("zclaw configuration exceeds the serial frame limit")

    with serial.Serial(sys.argv[1], baudrate=115200, timeout=0.5, write_timeout=5) as port:
        port.reset_input_buffer()
        # End an incomplete terminal line before sending the un-echoed frame.
        port.write(b"\n\x1e" + payload + b"\n")
        deadline = time.monotonic() + 10
        while time.monotonic() < deadline:
            response = port.readline().strip()
            if response == b"ZCLAW_PROVISION_OK":
                return
            if response == b"ZCLAW_PROVISION_ERROR":
                sys.exit("zclaw rejected the settings or could not write to NVS")
    sys.exit("No acknowledgement from zclaw. Check the serial port and running firmware.")


if __name__ == "__main__":
    main()
