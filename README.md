# awesome-seeed-studio-xiao

EspHub projects and firmware examples for the **Seeed Studio XIAO ESP32-S3** series (`seeed-studio/xiao-esp32-s3`, `seeed-studio/xiao-esp32-s3-plus`, `seeed-studio/xiao-esp32-s3-sense`, `seeed-studio/xiao-esp32-s3-wio-sx1262-kit`).

## Supported Boards

| Board ID | Model | SoC | Flash | PSRAM |
|---|---|---|---|---|
| `seeed-studio/xiao-esp32-s3` | Seeed Studio XIAO ESP32-S3 | `esp32s3` | 8 MB (Quad) | Octal |
| `seeed-studio/xiao-esp32-s3-plus` | Seeed Studio XIAO ESP32-S3 Plus | `esp32s3` | 16 MB (Quad) | Octal |
| `seeed-studio/xiao-esp32-s3-sense` | Seeed Studio XIAO ESP32-S3 Sense | `esp32s3` | 8 MB (Quad) | Octal |
| `seeed-studio/xiao-esp32-s3-wio-sx1262-kit` | Seeed Studio XIAO ESP32-S3 & Wio-SX1262 Kit | `esp32s3` | 8 MB (Quad) | Octal |

## Projects (1)

| Slug | Name | Boards | EspHub Project ID |
|---|---|---|---|
| `xiao-lorahub` | [XIAO LoRaWAN Gateway](projects/xiao-lorahub) | XIAO ESP32-S3 & Wio-SX1262 Kit | [e3394463-b7c5-410a-ae32-84ad69ddc299](https://esphub.ai/projects/e3394463-b7c5-410a-ae32-84ad69ddc299) |

## Local Validation & Build

```bash
npm run validate
npm test
python3 scripts/build.py --all --out dist
```

## Return to EspHub Bootloader

For an in-app **Return to EspHub Bootloader** action, include `eh_agent.h` and call `eh_enter_bootloader()` after `eh_agent_start()` succeeds. The device restarts on success. If the call returns an error, report it in the application.
