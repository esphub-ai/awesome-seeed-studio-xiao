# Fingertype XIAO

Use an HLK-ZW111 fingerprint reader with a **Seeed Studio XIAO ESP32-S3** to trigger a Bluetooth keyboard action. One finger can lock a Mac with Control–Command–Q. Another can verify a match without sending keystrokes. An optional third action types the password for one of four accounts.

[PCB and fabrication files](#carrier-pcb-v1) · [Complete BOM](#bill-of-materials) · [Print files and CAD](#print-the-r63-enclosure) · [Assembly](#fingerprint-mount) · [Enrollment](#first-match)

![Fingertype R6.3 enclosure and close-up of the recessed switch](hardware/enclosure/Y6-R6.3.png)

## Carrier PCB v1

The 20 × 34.2 mm carrier fits under a headerless XIAO. The prototype uses the **J3 rear solder pads** for the fingerprint cable. The white J2 socket in the PCB rendering is an alternate connection. The case model uses J3.

> [!WARNING]
> **Battery current limit on v1.** SW1 sits in the battery path, including charging. The original MSK12C02 is rated for 50 mA at 12 V DC. XIAO Wi-Fi peaks can exceed that rating. Start with USB power and the cell disconnected. Before battery operation, use a switching solution rated for both peak load and charging current and verify the footprint, travel and case clearance. The published v1 layout records the original prototype.

![Carrier in perspective, top view and rear view with USB-C at the top](hardware/pcb/out/fingertype-xiao-pcb-preview.png)

| Task | Files |
| --- | --- |
| Review the circuit | [Schematic PDF](hardware/pcb/out/fingertype-xiao-schematic.pdf) · [KiCad schematic](hardware/pcb/fingertype-xiao.kicad_sch) · [Net definitions](hardware/pcb/scripts/netlist.py) |
| Edit the board | [KiCad 9 project](hardware/pcb/fingertype-xiao.kicad_pro) · [Layout](hardware/pcb/fingertype-xiao.kicad_pcb) · [Libraries](hardware/pcb/lib) · [Generators](hardware/pcb/scripts) |
| Fabricate the bare board | [Gerbers and drill files](hardware/pcb/out/fingertype-xiao-gerbers.zip?raw=true) · 2 layers, 1.6 mm FR-4, 1 mm corner radius |
| Order top-side assembly | [JLCPCB BOM](hardware/pcb/out/fingertype-xiao-bom-jlcpcb.csv) · [Placement CSV](hardware/pcb/out/fingertype-xiao-cpl-jlcpcb.csv) |
| Inspect the archived KiCad 9.0.9 checks | [ERC](hardware/pcb/out/reports/erc.json) · [DRC, connectivity and schematic parity](hardware/pcb/out/reports/drc.json) · [PCB guide in Chinese](hardware/pcb/README.md) |

[Download the repository ZIP](https://github.com/esphub-ai/awesome-seeed-studio-xiao/archive/refs/heads/main.zip) and open `projects/fingertype-xiao/hardware/pcb/` with its libraries intact. See [library credits and licenses](NOTICE.md). The assembly CSVs include J2. **Deselect J2 for the direct-wire build** and check Q1 and SW1 orientation in the placement preview. U1, the sensor and the battery are installed by hand. J1 and J3 are pads on the PCB.

## Bill of materials

[Download the full BOM as CSV](hardware/BOM.csv?raw=true). Quantities are for one unit. The entries for J2 and the tight keeper are alternatives. Check the contents of the XIAO and ZW111 kits before buying an antenna or cable separately.

### Electronics

| Item | Qty | Specification | Use | LCSC |
| --- | ---: | --- | --- | --- |
| Carrier | 1 | [Fingertype XIAO v1](hardware/pcb), 20 × 34.2 mm, two-layer 1.6 mm FR-4 | Fabricate from the Gerbers | — |
| U1 | 1 | Seeed Studio XIAO ESP32-S3, 8 MB flash | Standard module without pin headers | — |
| Antenna | 1 | 2.4 GHz adhesive FPC antenna with U.FL lead | Use the XIAO kit antenna | — |
| Reader | 1 | Hi-Link HLK-ZW111 round fingerprint module | Check the [sensor dimensions](#fingerprint-mount) before printing | — |
| J3 harness | 1 | Six-wire sensor cable with sensor-end plug | Use the kit cable. Solder the free ends to the rear pads | — |
| J1 battery | 1 | Protected 603040 LiPo, 1S, 3.7 V, nominal 600 mAh, with leads | Battery build only. Measured pack including protection board 41.78 × 29.53 × 5.56 mm | — |
| R1, R2 | 2 | 200 kΩ ±1%, 0603, UNI-ROYAL 0603WAF2003T5E | Battery divider | [C25811](https://www.lcsc.com/product-detail/C25811.html) |
| R3 | 1 | 10 kΩ ±1%, 0603, UNI-ROYAL 0603WAF1002T5E | Gate pull-up | [C25804](https://www.lcsc.com/product-detail/C25804.html) |
| C1 | 1 | 100 nF, 50 V, X7R, 0603, Yageo CC0603KRX7R9BB104 | ADC filter | [C14663](https://www.lcsc.com/product-detail/C14663.html) |
| C2 | 1 | 10 µF, 10 V, X5R, 0603, Samsung CL10A106KP8NNNC | 3.3 V decoupling | [C19702](https://www.lcsc.com/product-detail/C19702.html) |
| Q1 | 1 | AO3401A P-channel MOSFET, SOT-23 | Switches the reader supply | [C15127](https://www.lcsc.com/product-detail/C15127.html) |
| SW1 | 1 | Shou Han MSK12C02 right-angle SPDT slide switch | Original 50 mA part. See the battery warning above | [C431540](https://www.lcsc.com/product-detail/C431540.html) |
| J2 | 1 | JST SM06B-SRSS-TB(LF)(SN), 6 positions, 1 mm pitch | Optional socket build only. Omit for J3 | [C160405](https://www.lcsc.com/product-detail/C160405.html) |
| J2 harness | 1 | 6-position, 1 mm pitch cable, pin 1 to pin 1 | Socket build only. Replaces the J3 harness | — |

### Mechanical parts and supplies

| Item | Qty | Specification | Use |
| --- | ---: | --- | --- |
| Tray | 1 | [Tray.stl](hardware/enclosure/Print/Tray.stl) | R6.3 base with four support posts |
| Lid | 1 | [Lid.stl](hardware/enclosure/Print/Lid.stl) | R6.3 face shell with integral hooks |
| Bridge | 1 | [Bridge.stl](hardware/enclosure/Print/Bridge.stl) | Supports the PCB above the cell |
| Keeper | 1 | [Keeper-R6.1.stl](hardware/enclosure/Print/Keeper-R6.1.stl) | Standard R6.3 sensor retainer |
| Alternate keeper | 1 | [Keeper-tight.stl](hardware/enclosure/Options/Keeper-tight.stl) | Optional replacement for loose sensor hooks |
| Shim | 0–1 | Insulating ring, OD 18.72, ID 16.60 mm | Optional soft pad or one [printed shim](hardware/enclosure/Options/Shims.stl) to suit the measured gap |
| Fasteners | 4 | M2 × 8 mm self-tapping screws for plastic, head Ø ≤ 3.9 mm | Secure the shells after checking the fit |
| Insulation | 1 set | Thin electrical insulation under the board, about 0.2 mm available | Cover exposed joints. Leave clearance above the pouch |
| Filament | 1 set | PLA for the four printed parts | About 25 g of solid geometry at 1.24 g/cm³, plus supports and tests |
| Assembly supplies | As needed | Electronics solder, flux and thin insulating tape | Use tape to secure the lead routing |

## Print the R6.3 enclosure

The assembled shell measures **60 × 39.1 × 25 mm**. Print one each of the four standard STL files in the [Print folder](hardware/enclosure/Print). The keeper retains its R6.1 filename. The matched R6.3 lid and tray form a 7.6 × 2.8 mm switch opening. Use an insulating plastic tool to move the switch sideways. No external slider is needed.

| Purpose | Design files |
| --- | --- |
| Inspect the assembly | [Full model with wiring, battery and antenna (GLB)](hardware/enclosure/Y6-R6.3.glb?raw=true) · [Shell and sensor fit (STEP)](hardware/enclosure/R6.3-Fit.step?raw=true) · [Sensor (STEP)](hardware/enclosure/Fingerprint.step?raw=true) |
| Edit or reproduce it | [CadQuery and simulation sources](hardware/enclosure/Engineering) · [Dimensions](hardware/enclosure/Engineering/dims.py) · [Sensor geometry](hardware/enclosure/Engineering/sensor.py) · [Chinese assembly guide](hardware/enclosure/README.md) |
| Check the fit before a full print | [Seat gauge](hardware/enclosure/Fit-test/Gauge.stl) · [Partial lid](hardware/enclosure/Fit-test/Trial.stl) · [Dummy reader](hardware/enclosure/Fit-test/Replica.stl) |
| Adjust the fit | [Tighter keeper](hardware/enclosure/Options/Keeper-tight.stl) · [Three shims (STL)](hardware/enclosure/Options/Shims.stl) · [Shim plate (Bambu Studio 3MF)](hardware/enclosure/Options/Shims.3mf?raw=true) |
| Review the checks | [Assembly simulation](hardware/enclosure/sim.log) · [Harness paths](hardware/enclosure/h.log) · [Switch opening slice samples](hardware/enclosure/window.csv) |

Use millimetres, 100% scale and the supplied orientations. Put the lid exterior on the bed and the keeper recess facing up. The reference slice used PLA, a 0.4 mm nozzle, 0.16 mm layers, a 0.20 mm first layer, four walls, Arachne and 100% infill. Review support under the hooks in your slicer. PLA hooks can split along layer lines. Test with the dummy before using the actual reader.

## Fingerprint mount

1. Rest the lid upside down with space under the touch surface. Seat the white flange on the inner shoulder with the connector toward the switch. The measured flange is Ø20.95 mm. The front boss is Ø18.92 × 2.00 mm and the rear boss is Ø18.85 × 2.32 mm. The 1.30 mm flange thickness, three lugs and connector envelope are estimates.
2. Fit the keeper without a shim first. Measure the seat-to-recess distance and subtract the module thickness from its front shoulder to its rear flat face. The model gives 4.00 − 3.62 = 0.38 mm. If clearance is zero or negative, stop and check seating and dimensions.
3. For axial play, fit **one** insulating ring between the rear shoulder and the keeper. The shim plate has 0.20, 0.28 and 0.36 mm rings from left to right. Slice separately with a 0.20 mm first layer and 0.08 mm subsequent layers. Check the printed thickness. A rigid ring must fit without compressing the sensor.
4. Feed the free plug through the keeper and ring if the cable is already soldered. Press the keeper straight in until both hooks engage. Insert the plug by its housing. If the hooks barely overlap, try the tight keeper instead. Its end notches are 6.20 × 1.18 mm instead of 7.00 × 1.30 mm. The retrofit parts have been checked digitally and still need a physical fit check.

## Wiring

Disconnect USB and the battery for soldering and continuity tests. The battery side of SW1 stays live with a connected cell even when switched off.

1. Fit the passives and Q1. Align U1 with USB-C flush at the top edge. Tack opposite corners, solder the 14 castellations, then feed solder into both rear plated holes marked **BAT+** and **GND** to reach the XIAO battery pads. Inspect for bridges.
2. With the **rear of the carrier facing you and USB-C up**, follow the table left to right. **Red is sensor ground on the supplied cable.** Verify pin numbers with a meter because cable colors vary. J2 and J3 are wired in parallel.

| J3 mark | Kit lead | Sensor pin | Function | Carrier connection |
| --- | --- | ---: | --- | --- |
| R | Red | 6 | GND | Common ground |
| K | Black | 5 | RX | D4 / GPIO5, UART1 TX |
| Y | Yellow | 4 | TX | D7 / GPIO44, UART1 RX |
| G | Green | 3 | VCC | Q1 drain, switched 3.3 V |
| B | Blue | 2 | TOUCH_OUT | D1 / GPIO2, active-high wake |
| W | White | 1 | V_TOUCH | Always-on 3.3 V |

D2 / GPIO3 pulls Q1's gate low to power the reader. R3 pulls the gate up. D0 / GPIO1 measures half of switched battery voltage through R1 and R2. Leave D3 disconnected. UART1 uses 57600 baud, 8N1.

3. Check BAT+ and 3V3 for shorts to ground. Check that J1 positive connects to BAT+ in only one switch position. Connect the antenna and test on USB first. Follow the battery warning above before fitting a cell. Verify **J1 polarity from the silkscreen** separately from the sensor colors.
4. With USB-C at the top, lay the pack across the tray with the protection board on the right. Route the leads left under the carrier. Fit the bridge with its crossbar toward USB-C, then seat the board with SW1 in the U-shaped opening. Insulate exposed joints. Keep the pouch clear of sharp edges and pressure.
5. Position the FPC antenna inside the left side of the lid. Keep it away from metal and test the radio before fixing it down. Leave enough slack to open the case. The simulated sensor paths span 68–79 mm and the battery paths 53–57 mm. Dry-fit the harness before trimming.
6. Confirm the keeper lands on all four support posts. Check that the leads clear the posts, clips and cell. Close the side snaps and secure the shells with the four screws. Stop if a screw starts pulling a gap closed. Verify USB insertion and both switch positions.

If only the shell seams feel loose, check the four screw bosses and fasteners. Changing the keeper adjusts the sensor mount only.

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
