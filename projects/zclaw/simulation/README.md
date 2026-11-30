# ESP32-C3 QEMU serial verification

Use ESP-IDF v5.5.4 with Espressif's RISC-V QEMU tool, Pillow and DejaVu Sans Mono.

```bash
python "$IDF_PATH/tools/idf_tools.py" install qemu-riscv32
source "$IDF_PATH/export.sh"
python -m pip install Pillow
./projects/zclaw/simulation/capture.sh
```

The script loads the patched app into `ota_2` at `0x220000` and starts it using the ESP-IDF second-stage bootloader. It uses the production configuration with the serial channel switched to UART0 and the physical BOOT button check skipped. QEMU does not model the pin pull-up. The run asserts diagnostics, GPIO writes, serial settings validation, and a namespace-scoped factory reset that preserves an EspHub NVS marker. Both images are rendered from the captured serial output.

The simulation does not cover EspHub Launcher handoff, real Wi-Fi, USB Serial/JTAG hardware, GPIO electrical behavior, Telegram, NTP or a live LLM request. No provider credentials are used.
