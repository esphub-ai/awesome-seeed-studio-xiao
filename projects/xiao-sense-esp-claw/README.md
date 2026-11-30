# ESP-Claw Edge Agent

This port runs Espressif's ESP-Claw configuration portal and edge agent on
the Seeed Studio XIAO ESP32-S3 Sense. The upstream board configuration keeps
the OV2640 camera, PDM microphone and optional FAT32 microSD card. The app
uses onboard flash for writable storage when the SD card is unavailable.

- [ESP-Claw upstream source and Apache-2.0 license](https://github.com/espressif/esp-claw/tree/50072775cfa20d7ce25a9b27591d9d7c8b9dbab5)
- [Upstream board documentation](https://github.com/espressif/esp-claw/tree/50072775cfa20d7ce25a9b27591d9d7c8b9dbab5/application/edge_agent/boards/seeedstudio/xiao_esp32s3_sense)
- [Setup portal simulation](simulation/README.md)

The firmware keeps ESP-Claw's own provisioning portal. If Claw has no
station credentials, it uses the most recent EspHub network because the
upstream configuration supports one station credential. Build with
ESP-IDF 5.5.4 and EspHub SDK 9.1.0 from the repository root.

```sh
python3 scripts/build.py --project xiao-sense-esp-claw --out dist
```
