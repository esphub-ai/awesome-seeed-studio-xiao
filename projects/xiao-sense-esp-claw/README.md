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

## Flash layout

The two EspHub Launcher slots and existing shared data occupy the first
`0x220000` bytes. The 8 MiB board has 6,016 KiB from there to the end of flash.

| Partition | Offset | Size | Contents |
|---|---:|---:|---|
| app | `0x220000` | 3,200 KiB | ESP-Claw and EspHub SDK |
| system | `0x540000` | 2,304 KiB | Read-only FAT with generated skills, Lua resources and upstream assets |
| storage | `0x780000` | 512 KiB | Wear-levelled FAT with upstream storage seed files |

In the sizing build, the app was 3,231,824 bytes. ESP-IDF's 4 KiB-sector FAT
generators required 2,296 KiB for the 153 staged system files (1,768,657 bytes
of file contents) and 116 KiB for the seven storage seed files (30,716 bytes).
The flash storage partition uses the remaining capacity for runtime writes.

The app and both FAT images are published together. The build preserves the
board's USB Serial/JTAG console and uses a single shared ESP-MQTT component
for ESP-Claw and EspHub SDK.
