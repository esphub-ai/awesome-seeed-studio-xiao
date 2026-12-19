# awesome-seeed-studio-xiao

EspHub projects and firmware examples for the **Seeed Studio XIAO ESP32** series (`seeed-studio/xiao-esp32-s3`, `seeed-studio/xiao-esp32-s3-plus`, `seeed-studio/xiao-esp32-s3-sense`, `seeed-studio/xiao-esp32-s3-wio-sx1262-kit`, `seeed-studio/xiao-esp32-c3`, `seeed-studio/xiao-esp32-c5`, `seeed-studio/xiao-esp32-c6`).

## On EspHub

[EspHub](https://esphub.ai) gives coding agents such as Claude Code, Codex, and Cursor MCP tools to build, wirelessly OTA-flash, roll back, and remotely access ESP32 boards. The projects in this repository are published to the EspHub catalog and can be installed over the air.

- **Board pages:** [Seeed Studio XIAO ESP32-S3](https://esphub.ai/boards/seeed-studio/xiao-esp32-s3) · [Seeed Studio XIAO ESP32-S3 Plus](https://esphub.ai/boards/seeed-studio/xiao-esp32-s3-plus) · [Seeed Studio XIAO ESP32-S3 Sense](https://esphub.ai/boards/seeed-studio/xiao-esp32-s3-sense) · [Seeed Studio XIAO ESP32-S3 & Wio-SX1262 Kit](https://esphub.ai/boards/seeed-studio/xiao-esp32-s3-wio-sx1262-kit) · [Seeed Studio XIAO ESP32-C3](https://esphub.ai/boards/seeed-studio/xiao-esp32-c3) · [Seeed Studio XIAO ESP32-C5](https://esphub.ai/boards/seeed-studio/xiao-esp32-c5) · [Seeed Studio XIAO ESP32-C6](https://esphub.ai/boards/seeed-studio/xiao-esp32-c6)
- **Project pages:** [Fingertype XIAO](https://esphub.ai/projects/fingertype-xiao) · [XIAO Blink Web](https://esphub.ai/projects/xiao-blink-web) · [XIAO LoRaWAN Gateway](https://esphub.ai/projects/xiao-lorawan-gateway) · [zclaw](https://esphub.ai/projects/zclaw) · [ESP-Claw Edge Agent](https://esphub.ai/projects/esp-claw-edge-agent)
- **Compare:** [ESP32 camera boards](https://esphub.ai/boards/best/esp32-camera) · [Wi-Fi 6 / Thread / Zigbee boards](https://esphub.ai/boards/best/esp32-wifi6-thread)
- **Browse:** [All Seeed Studio boards](https://esphub.ai/boards/seeed-studio) · [All ESP32 boards](https://esphub.ai/boards) · [All projects](https://esphub.ai/projects)

## Supported Boards

| Board ID | Model | SoC | Flash | PSRAM |
|---|---|---|---|---|
| `seeed-studio/xiao-esp32-s3` | Seeed Studio XIAO ESP32-S3 | `esp32s3` | 8 MB (Quad) | Octal |
| `seeed-studio/xiao-esp32-s3-plus` | Seeed Studio XIAO ESP32-S3 Plus | `esp32s3` | 16 MB (Quad) | Octal |
| `seeed-studio/xiao-esp32-s3-sense` | Seeed Studio XIAO ESP32-S3 Sense | `esp32s3` | 8 MB (Quad) | Octal |
| `seeed-studio/xiao-esp32-s3-wio-sx1262-kit` | Seeed Studio XIAO ESP32-S3 & Wio-SX1262 Kit | `esp32s3` | 8 MB (Quad) | Octal |
| `seeed-studio/xiao-esp32-c3` | Seeed Studio XIAO ESP32-C3 | `esp32c3` | 4 MB (Quad) | — |
| `seeed-studio/xiao-esp32-c5` | Seeed Studio XIAO ESP32-C5 | `esp32c5` | 8 MB (Quad) | Quad |
| `seeed-studio/xiao-esp32-c6` | Seeed Studio XIAO ESP32-C6 | `esp32c6` | 4 MB (Quad) | — |

Partition tables: 4 MB boards use `common/partitions/4mb.csv` (a 1.875 MiB application slot that fills the flash after the two 1 MiB EspHub Launcher slots, with no default LittleFS partition); 8 MB and 16 MB boards use `8mb.csv` and `16mb.csv` (a 4 MiB or 8 MiB application slot followed by a LittleFS `data` partition).

## Projects (5)

| Slug | Name | Boards | EspHub Project ID |
|---|---|---|---|
| `fingertype-xiao` | [Fingertype XIAO](projects/fingertype-xiao) | XIAO ESP32-S3 + HLK-ZW111 | [280044e6-1fe4-49b3-bd0f-93ae2287f347](https://esphub.ai/projects/280044e6-1fe4-49b3-bd0f-93ae2287f347) |
| `xiao-blink` | [XIAO Blink Web](projects/xiao-blink) | XIAO ESP32-C5, C6, S3, S3 Plus, S3 Sense, S3 & Wio-SX1262 Kit | [f9131082-10a2-4936-bd31-9f250416536c](https://esphub.ai/projects/f9131082-10a2-4936-bd31-9f250416536c) |
| `xiao-lorahub` | [XIAO LoRaWAN Gateway](projects/xiao-lorahub) | XIAO ESP32-S3 & Wio-SX1262 Kit | [e3394463-b7c5-410a-ae32-84ad69ddc299](https://esphub.ai/projects/e3394463-b7c5-410a-ae32-84ad69ddc299) |
| `xiao-sense-esp-claw` | [ESP-Claw Edge Agent](projects/xiao-sense-esp-claw) | XIAO ESP32-S3 Sense | [9751e181-7bbe-4375-8503-5376f27a37de](https://esphub.ai/projects/9751e181-7bbe-4375-8503-5376f27a37de) |
| `zclaw` | [zclaw](projects/zclaw) | XIAO ESP32-C3 | [aa8e7f9a-ec73-4482-a6b5-3936707f35bb](https://esphub.ai/projects/aa8e7f9a-ec73-4482-a6b5-3936707f35bb) |

## Local Validation & Build

```bash
npm run validate
npm test
python3 scripts/build.py --all --out dist
```

## Return to EspHub Bootloader

None of these boards supports held-key recovery. Every XIAO board has only a BOOT and a RESET button, and BOOT is a strapping pin: holding it at power-on starts the ROM download mode instead of the application.

| Board | Held-key button |
|---|---|
| `seeed-studio/xiao-esp32-s3` | None (BOOT is strapping pin GPIO0) |
| `seeed-studio/xiao-esp32-s3-plus` | None (BOOT is strapping pin GPIO0) |
| `seeed-studio/xiao-esp32-s3-sense` | None (BOOT is strapping pin GPIO0) |
| `seeed-studio/xiao-esp32-s3-wio-sx1262-kit` | None (BOOT is strapping pin GPIO0) |
| `seeed-studio/xiao-esp32-c3` | None (BOOT is strapping pin GPIO9) |
| `seeed-studio/xiao-esp32-c5` | None (BOOT is strapping pin GPIO28) |
| `seeed-studio/xiao-esp32-c6` | None (BOOT is strapping pin GPIO9) |

For an in-app **Return to EspHub Bootloader** action, include `eh_agent.h` and call `eh_enter_bootloader()` after `eh_agent_start()` succeeds. The device restarts on success. If the call returns an error, report it in the application.
