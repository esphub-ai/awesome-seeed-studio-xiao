# XIAO Blink Web

Yellow USER LED blink demo with physical `BOOT` button toggle and built-in Web UI for Seeed Studio XIAO ESP32 boards.

## Features

- **Default yellow LED blink**: Starts blinking the onboard active-low USER LED (`L`) at 500 ms interval.
- **Physical button toggle**: Press the onboard `BOOT` button (`B`) to toggle between **Blink** and **Solid On** (debounced, 30 ms).
- **Built-in Web Server & UI (port 80)**: Switch between **Blink**, **Solid On**, and **Off**, adjust the blink interval (`200 ms` / `500 ms` / `1000 ms`), view live button press count and GPIO info, or restart into EspHub Bootloader.
- **EspHub Tunnel + CLI**: Automatically enables `eh_tunnel_enable()` (`https://<device-slug>.esphub.sh`) on PSRAM-equipped XIAO boards (ESP32-C5 and ESP32-S3 family) while continuing in LAN HTTP mode on XIAO ESP32-C6. Also registers the `led` EspHub command (`led status|blink [ms]|solid|off|toggle`).

## Supported Boards & Pinout

| Board ID | SoC | USER LED (active-low) | BOOT Button (active-low) | Web Access |
|---|---|---|---|---|
| `seeed-studio/xiao-esp32-c5` | `esp32c5` | `GPIO27` | `GPIO28` | LAN + EspHub Tunnel |
| `seeed-studio/xiao-esp32-c6` | `esp32c6` | `GPIO15` | `GPIO9` | LAN HTTP (no PSRAM) |
| `seeed-studio/xiao-esp32-s3` | `esp32s3` | `GPIO21` | `GPIO0` | LAN + EspHub Tunnel |
| `seeed-studio/xiao-esp32-s3-plus` | `esp32s3` | `GPIO21` | `GPIO0` | LAN + EspHub Tunnel |
| `seeed-studio/xiao-esp32-s3-sense` | `esp32s3` | `GPIO21` | `GPIO0` | LAN + EspHub Tunnel |
| `seeed-studio/xiao-esp32-s3-wio-sx1262-kit` | `esp32s3` | `GPIO21` | `GPIO0` | LAN + EspHub Tunnel |

> `seeed-studio/xiao-esp32-c3` is excluded because it has no programmable onboard USER LED (only a hardware charging LED).

## HTTP API

- `GET /` — Embedded single-page Web UI
- `GET /api/status` — JSON snapshot of LED mode, physical state, blink interval, BOOT press count, GPIOs, IP, and tunnel status
- `POST /api/mode` — Set mode/interval with JSON body `{"mode":"blink"|"solid"|"off"|"toggle","period_ms":500}`
- `POST /api/toggle` — Toggle between `blink` and `solid`
- `POST /api/bootloader` — Restart into EspHub Bootloader (`eh_enter_bootloader()`)
