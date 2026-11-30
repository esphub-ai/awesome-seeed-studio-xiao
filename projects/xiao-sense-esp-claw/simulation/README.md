# ESP-Claw setup portal simulation

Run `./capture.sh` with Node.js, npm, Chromium, curl and GNU tar installed.
Set `CHROMIUM` to the executable path if needed. The script verifies the
pinned ESP-Claw archive, serves the exact gzip HTML bundle embedded by the
firmware, and runs it in Chromium against local simulated device API responses.

The test opens the first-use wizard, enters a placeholder model and key,
checks the configuration POST, and verifies the transition to messaging
setup. Both screenshots are captured from the running upstream portal.
The API responses are simulated in the browser. This check does not
exercise boot, Wi-Fi, NVS, camera, microphone, SD, or a live LLM.
