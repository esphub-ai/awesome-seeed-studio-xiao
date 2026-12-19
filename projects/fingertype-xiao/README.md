# Fingertype XIAO

Use an HLK-ZW111 fingerprint reader with a **Seeed Studio XIAO ESP32-S3** to trigger a Bluetooth keyboard action. One finger can lock a Mac with Control–Command–Q. Another can verify a match without sending keystrokes. An optional third action types the password for one of four accounts.

## Wiring

Disconnect both USB and the battery before wiring. Use the sensor pin labels to identify the leads. Wire the antenna to the XIAO and keep it clear of the battery and metal sensor housing.

| XIAO | Connect to |
| --- | --- |
| 3V3 | ZW111 V_Touch and AO3401A source. Keep V_Touch powered through sleep. |
| D1 / GPIO2 | ZW111 TOUCH_OUT, active high |
| D2 / GPIO3 | AO3401A gate with a 10 kΩ pull-up to 3V3. Connect its drain to ZW111 VCC. |
| D4 / GPIO5 (TX) | ZW111 RX, 57600 baud, 8N1 |
| D7 / GPIO44 (RX) | ZW111 TX |
| GND | ZW111 ground and common circuit ground |
| BAT+ and BAT− (optional) | Protected single-cell 3.7 V LiPo with a switch in series on the positive lead. Check polarity before connecting. |
| D0 / GPIO1 (optional) | Midpoint of two 200 kΩ resistors between BAT+ and ground. Add 100 nF from D0 to ground. |

Use the MOSFET to switch the sensor supply. Keep D3 disconnected in this arrangement. Without the voltage divider, the battery display can show USB mode.

## First match

1. Install the EspHub Bootloader for the 8 MB XIAO ESP32-S3 and provision Wi-Fi. Install Fingertype XIAO from EspHub. Pair **Fingertype** in Bluetooth settings.
2. Start from reset with a USB data cable connected to an awake computer. Open the device's EspHub web page. A recognized USB Serial/JTAG connection prevents automatic sleep by default. You can also click **保持唤醒** (stay awake).
3. Under **指纹录入与绑定**, enter a finger label. Select **仅验证 (不打字)** for your first test. Click **开始录入**. Place the same finger on the reader four times, lifting after each green flash. Wait for **录入成功**. A subsequent verification-only match flashes blue twice.
4. To lock a Mac, enroll a different finger with **快捷键: ⌃⌘Q 锁屏**. For account typing, save a disposable test string under **账户密码** first. Select the corresponding account during enrollment. Test with auto-Enter disabled and focus a blank text field.

The Chinese web UI runs through the EspHub tunnel. The screenshots show simulated device status.

![Status and actions](images/cover.png)
![Enrollment after two samples](images/enrollment.png)

## Power and reset

The board sleeps after 15 seconds of inactivity by default. Touch wakes BLE only. Tap BOOT briefly or reset the board to start Wi-Fi and EspHub. Holding BOOT for 10 seconds while running requests erasure of fingerprint templates, app settings, accounts and Bluetooth bonds. EspHub registration is preserved.

## Security limits

- The keyboard cannot tell which field has focus. Account typing sends Shift and Backspace, then types into the active field and can press Enter. Use verification or the lock shortcut for sensitive environments.
- Pair in a trusted location. BLE uses Just Works pairing. This project does not provide Touch ID, a passkey or hardware-backed password storage.
- Fingerprint templates stay on the sensor. Passwords are encrypted with AES-256-GCM, but the key and ciphertext share the board's NVS. Protect physical access and your EspHub account. Remove credentials and templates before handing over the hardware.

## Build and test

From the repository root with ESP-IDF v5.5.4 active, run

```sh
python3 scripts/build.py --project fingertype-xiao --out dist
cd projects/fingertype-xiao
gcc -Wall -Wextra -Werror -DHOST_TEST -Ifingertype tests/test_host.c -o /tmp/fingertype-tests
/tmp/fingertype-tests
```

The app uses the standard 4 MiB slot at `0x220000`. No additional data image is required.
