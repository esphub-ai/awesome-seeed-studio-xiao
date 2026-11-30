# LoRaHUB web interface simulation

From the repository root, run:

```bash
projects/xiao-lorahub/simulation/capture.sh
```

The script needs CMake, a host C compiler, Git and Chromium. It compiles the pinned upstream HTTP server, JSON parser and radio configuration validation code. It starts the upstream server with a host adapter, dispatches the registered GET and POST handlers, checks that submitting the form changes the channel, and reads back the updated configuration. Chromium renders the HTML emitted by the root handler for the cover. The route results are in `capture.log`.

The host adapter supplies HTTP transport, an example MAC address and in-memory configuration. Flash persistence, BLE provisioning, ESP32 Wi-Fi and actual LoRa RF and LNS packet forwarding require device testing.
