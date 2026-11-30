# zclaw for Seeed Studio XIAO ESP32-C3

zclaw runs an LLM assistant with a USB serial console, optional Telegram, GPIO tools, schedules and persistent memories.

The [Seeed Studio community project](https://github.com/Seeed-Studio/OSHW-XIAO-Series/tree/35222e602271ab2aa97b83a787a37c4f2d047611/projects/community-diy-projects/XIAO_ESP32C3_AI_Assistant) includes a firmware snapshot. This port builds the original native [tnm/zclaw v2.13.0 source](https://github.com/tnm/zclaw/tree/e3ad271244c1f2e01f4df6e81c2bab346e95d1b1) under the included MIT license.

## Setup

Install the app through EspHub and boot it. Close other serial monitors before running the provisioning script. The script uses the upstream provider, model, Wi-Fi and optional Telegram prompts. Install Python's `pyserial` package before running it.

```bash
python3 -m pip install pyserial
./projects/zclaw/provision.sh --port /dev/ttyACM0
```

Use the serial port for your board, then restart the app or enter `/reboot` over USB serial. Use `/help`, `/diag` and `/wifi status` to inspect the app. API credentials are entered at setup and stored in zclaw's NVS namespace. The EspHub provisioning script writes that configuration over the running app's serial connection. The unmodified upstream provisioning script writes an entire NVS image and would erase EspHub registration.

zclaw owns the Wi-Fi station. It uses the most recent EspHub network if it has no zclaw-specific network. The SDK learns the network when the station obtains an IP. The 4 MB layout leaves 1.875 MiB for the app, with shared NVS for settings, schedules and memories. Use `/factory-reset confirm` over USB serial to clear zclaw's namespaces. Holding BOOT at power-on enters the ESP32-C3 ROM downloader. EspHub Bootloader handles updates.

## Verification

See [simulation](simulation/README.md) for the QEMU commands, scope and serial log.
