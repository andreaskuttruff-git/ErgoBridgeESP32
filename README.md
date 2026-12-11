# ErgoBridge

ESP32 firmware that connects to the RS232 port of a **daum electronic ergo_bike** cockpit (developed on an
ergo_bike 8008 TRS) and offers the bike as a standard **Bluetooth LE smart trainer** (Fitness Machine
Service, FTMS). Training apps such as [ErgoWattControl](https://github.com/andreaskuttruff-git/ErgoWattControl)
and MyWhoosh, later also Zwift, Rouvy, Kinomap or TrainerRoad, can then read power, cadence and heart rate and
set the brake power.

The Daum protocol code is a port of ErgoWattControl's tested C# implementation (address query, cockpit type
→ 400/800 W limit, free training, Set_Watt in 5 W steps, Run_Data, reply echo check, quick retries,
reconnect and re-initialisation after a cockpit reset).

## Status

| Milestone | Content | State |
|---|---|---|
| M1 | Daum protocol, self-healing bike logic, simulated cockpit, unit tests, serial console | done |
| M2 | Bluetooth LE: FTMS (ERG / target power), Cycling Power, Heart Rate, Device Information | done, tested on the board |
| M3 | FTMS driver in ErgoWattControl | done (v2.3.1), tested with the bridge |
| M3b | Test mode (button, LED, signal test), cockpit simulator for a PC COM port | done, tested on the board |
| M4 | RS232 hardware (MAX3232) on the real cockpit | done, tested on the ergo_bike 8008 TRS with ErgoWattControl (power, cadence, pulse) |
| M5 | Real rides, reconnect tests | |
| M6 | Simulation mode (grade → power) for Zwift & co. | started: MyWhoosh ridden, power arrives, ERG workouts set the power; simulation mode built (firmware 0.3.1, unit tests), settings tool ErgoBridgeSetup; shift buttons (firmware 0.4.0); routes not yet ridden |

## Bluetooth

The bridge advertises as **ErgoBridge** with these services:

| Service | Content |
|---|---|
| Fitness Machine 0x1826 | Indoor Bike Data (speed, cadence, distance, power, heart rate, time; 1 Hz), Supported Power Range (25 W … cockpit maximum, 5 W steps), Control Point: Request Control, Reset, **Set Target Power**, **Set Indoor Bike Simulation**, Start, Stop/Pause; Fitness Machine Status |
| Cycling Power 0x1818 | power and crank revolutions (for watches and apps that only read CPS) |
| Heart Rate 0x180D | the cockpit's pulse, when it has one |
| Device Information 0x180A | manufacturer, model, firmware version |
| User Data 0x181C | Weight 0x2A98 (read/write): the rider's weight for the simulation mode, if an app writes it |
| ErgoBridge status `c7b6d000-4e2a-4f69-9a5e-2d0e8b3f1a01` | characteristic `c7b6d001-…`: version, cockpit connected, cockpit type, max. watt, target limit, target watt; characteristic `c7b6d002-…` (read/write, 6 bytes): layout version 1, rider and bike weight in 0.1 kg (uint16 each), start gear – a valid write is stored in flash |

Behaviour worth knowing:
- Only the connection that sent *Request Control* may set the power; others can read.
- When the controlling app disconnects, its target is kept for 10 s (app restart), then lowered to 80 W if it was higher. *Reset* lowers it to 80 W at once.
- While the cockpit isn't pedalled, the reported power is 0 W.
- In simulation mode the reported speed is the virtual one (cadence × gear), see below.
- Resistance levels are not supported.

### Training apps

| App | State |
|---|---|
| ErgoWattControl | tested at the real cockpit: power, cadence, pulse, target power |
| MyWhoosh | ridden: connects as smart trainer, heart rate and cadence sensor; the power arrives; ERG in workouts sets the cockpit's power (5 W steps); routes with the [shift buttons](#shifting) (firmware 0.4.0), not yet ridden |

MyWhoosh's device screen with the bridge connected:

<img src="docs/mywhoosh-devices.png" alt="MyWhoosh device connection screen: the ErgoBridge connected as smart trainer, heart rate and cadence, ready to ride" width="560">

### Simulation mode (routes)

> **Not ridden yet:** routes need shifting while riding; the [shift buttons](#shifting) for it came with firmware
> 0.4.0 and still wait for the first ride. The simulation itself is tested on the PC.

On routes an app doesn't send a power but the gradient, wind and resistances (FTMS *Set Indoor Bike Simulation*).
The Daum cockpit only knows a power, so the bridge works it out, the same way ErgoWattControl does on its routes:

- **Virtual speed** = cadence × gear. The gear table is ErgoWattControl's MTB table: 28 gears, 2.0–7.4 m per crank
  revolution. Start gear 8, adjustable.
- **Power** = (mass × g × (gradient + rolling resistance) + air resistance) × speed, with the app's rolling and wind
  resistance. Every 2 s the average goes to the cockpit, rounded to 5 W, between 25 W and the cockpit's maximum.
  Downhill it stays at 25 W.
- **Mass** = rider + bike. FTMS doesn't carry the weight. The bridge keeps rider weight, bike weight and start gear
  in flash; set them once, then any 5 V supply will do. Defaults: rider 75 kg, bike 10 kg, start gear 8. Apps that
  use the User Data Service may also write the rider's weight there (the console then shows
  `BLE: app wrote the rider's weight`); that value holds until the next restart and is not stored.

**Setting them over Bluetooth: ErgoBridgeSetup.** A small Windows program that comes with the
[ErgoWattControl](https://github.com/andreaskuttruff-git/ErgoWattControl) setup (start menu: *ErgoBridgeSetup*). It
shows the values in a window and what the bridge has stored, and writes them on request. From the command line:

```powershell
Start-Process "$env:LOCALAPPDATA\Programs\ErgoWattControl\ErgoBridgeSetup.exe" -ArgumentList '--rider','130','--bike','12','--gear','1','--silent' -Wait -PassThru
```

`--silent` writes without a window and ends with an exit code (0 = done, 1 = wrong arguments, 2 = no bridge found or
Bluetooth off, 3 = the bridge didn't take the values). Without `--silent` the window opens with these values in its
fields. Values left out come from the last run; they are kept in `%APPDATA%\ErgoBridgeSetup\config.json`, the log
next to it. A training app may stay connected meanwhile. Needs firmware 0.3.1 or newer.

ErgoWattControl itself does the same: with the device *Bluetooth smart trainer*, its settings have a checkbox
*Send weights and start gear to the ErgoBridge automatically* (default) that writes its rider weight, bike weight and start gear to the bridge when it
connects, when they are changed, and as soon as the box is ticked; with the box unticked, *Send now* does it on
request.

Console commands for it (115200 baud):

| Command | Effect |
|---|---|
| `m 130` | rider's weight in kg, stored |
| `b 12` | bike's weight in kg, stored |
| `G 3` | start gear 1–28, stored (also sets the gear now) |
| `g 5` | gear 1–28 for now (not stored) |
| `+` / `-` | one gear up / down |
| `s` | status, with a `sim:` line: on/off, weights, gear, gradient |

Or over USB from Windows PowerShell (bridge on COM10):

```powershell
$p = New-Object System.IO.Ports.SerialPort COM10, 115200; $p.Open(); $p.WriteLine("m 130"); Start-Sleep 1; $p.ReadExisting(); $p.Close()
```

<a id="shifting"></a>**Shifting** goes through two push buttons in a small box on a cable to the bridge (firmware 0.4.0): **red on
GPIO22 = one gear heavier, blue on GPIO23 = one gear lighter**, each to GND. One press shifts one gear; held, it
shifts on after half a second about three times a second. The new gear counts at once, without waiting for the
2-second average. The cockpit's own +/- keys don't help: they don't reach the bridge in free training (the Daum
protocol only uses the gear in the cockpit's own distance programs). Each shift shows on the console as
`gear 8 -> 9 (button)`.

The shift box on top of the bridge: red and blue button, connected by a cable with a 3.5 mm stereo jack (its three
contacts for GPIO22, GPIO23 and GND) that plugs into the bridge's long side next to the LED. Plug it in before
riding: while the jack slides in, its contacts can touch GND for a moment and shift a gear or two.

<img src="docs/bridge-shift-box.jpg" alt="The shift box with a red and a blue button on top of the ErgoBridge; its cable plugs into a stereo jack socket on the bridge next to the LED, the green test button and the USB socket at the front" width="560">

While riding, every new target shows on the console as
`sim: +4.5 % grade, gear 3, 140 kg, 12.0 km/h -> 185 W`.

### What the app side needs

The bridge speaks **Bluetooth Low Energy (LE)** only, like every smart trainer. The PC, phone or tablet running
the training app needs:

- **Bluetooth 4.0 or newer with LE support** and the **central role** (it connects to the bridge). Classic-only
  Bluetooth 2.x/3.x adapters, as found in older desktops, don't work – even if headphones and phones pair fine
  with them. Seen here on an older desktop: Windows lists a "Generic Bluetooth Adapter", but LE is missing.
- For a PC without it: a USB Bluetooth stick with Bluetooth 5.x, e.g. **TP-Link UB500** (Realtek chip, plug and
  play on Windows 10/11, no extra driver). Cheap "CSR 5.0" clones often cause trouble on Windows.
- **Only one Bluetooth adapter is active** in Windows: disable the old one in Device Manager, then pair
  headphones, phone etc. again with the new stick.
- **Don't pair the bridge** in the Windows or phone Bluetooth settings – the app finds and connects it by
  itself. A pairing made there can get in the way.
- ErgoWattControl **v2.3.1 or newer** (earlier versions lost the connection on Windows 11 right after
  connecting).

To check a Windows PC, run [tools/bt-diagnose.ps1](tools/bt-diagnose.ps1) in Windows PowerShell 5.1:
```
powershell -ExecutionPolicy Bypass -File tools\bt-diagnose.ps1
```
It needs `Bluetooth LE: True` and `Central-Rolle: True`, and shows whether Windows knows an "ErgoBridge" and
whether it is (unnecessarily) paired.

## Hardware

Needed:

- ESP32 dev board with ESP32-WROOM-32 (`esp32dev`), e.g. an ESP32 DevKitC with 38 pins (AZ-Delivery), as in the
  bridge built here
- MAX3232 RS232 ↔ TTL converter for 3.3 V; one channel is enough (T1 transmit, R1 receive), e.g. a HW-027
  mini module (16 × 10 mm, no DB9)
- a serial cable with a **male** DB9 end, cut off (wires for pins 2, 3 and 5), or a solder-type male DB9
- a 1 kΩ resistor (pull-up from the ESP32's 5 V pin to pin 2)
- 5 V USB power supply and a Micro-USB cable (any PC USB port works too)

Recommended (the firmware works without them):

- a 10 µF electrolytic capacitor from EN to GND – flashing without holding BOOT
- a push button from GPIO12 to GND – test mode
- an LED with a 100 Ω series resistor from GPIO2 to GND – status
- a second push button from GPIO0 to GND – BOOT, if the board's own button is out of reach in a housing
- two push buttons from GPIO22 and GPIO23 to GND – shifting on routes (heavier / lighter); with a cable longer
  than about 1 m add 10 kΩ from each to **3V3** against interference

For the housing, as in the bridge built here:

- a small case, perfboard on standoffs
- female headers for the ESP32, so it can be taken out
- pin headers and short cables for the panel parts (LED, test and BOOT button)
- a USB panel socket with a short extension to the ESP32
- a cable gland for the serial cable

### Wiring

![Wiring: USB power supply, ESP32, MAX3232, 1 kOhm pull-up from 5 V, male DB9 with pins 2, 3 and 5 straight onto the cockpit, 10 uF on EN, LED and test button, shift buttons on GPIO22/23 through a stereo socket](docs/wiring.svg)

On the HW-027 the pads are marked with arrows, not names (measured at 3.3 V, against GND):

![HW-027 module with its eight pads labelled: left GND, VCC, R1IN, T1OUT; right R1OUT, T1IN, VCC, GND; and where each one goes](docs/hw-027-pads.jpg)

| Pad | Signal | Measured |
|---|---|---|
| arrow pointing away from the chip, on the side of chip pin 1 | T1OUT | about −5.5 V |
| arrow pointing to the chip, same side | R1IN | about 4.5 V (1 kΩ from 5 V against ~5 kΩ to GND inside) |
| arrow pointing away from the chip, other side | R1OUT | about 3.3 V |
| arrow pointing to the chip, other side | T1IN | about 3.3 V (GPIO17 idles high, T1OUT then about −5 V) |
| + / − | VCC / GND | |

The bridge plugs straight onto the cockpit's **female** DB9 connector (underside of the cockpit), checked on an
ergo_bike 8008 TRS:

| ESP32-WROOM-32 | ESP32 header pin | MAX3232 | Cockpit DB9 | Purpose |
|---|---|---|---|---|
| 3V3 | J2-1 | VCC | – | supply: **3.3 V, not 5 V** – the ESP32 pins are not 5 V tolerant |
| GND | J2-14 | GND | pin 5 | common ground – **pin 5 is needed**, without it the cockpit doesn't answer |
| GPIO17 (TX2) | J3-11 | T1IN → T1OUT | pin 3 | ESP32 transmits to the cockpit |
| GPIO16 (RX2) | J3-12 | R1OUT ← R1IN | pin 2 | cockpit transmits to the ESP32 |
| 5V | J2-19 | – | via **1 kΩ** to pin 2 | pull-up for the receive line, always on |
| EN | J2-2 | – | – | 10 µF to GND (flashing without holding BOOT) |
| GPIO2 | J3-15 | – | – | LED via 100 Ω to GND |
| GPIO12 | J2-13 | – | – | test button to GND (no pull-up resistor) |
| GPIO22 | J3-3 | – | – | shift button heavier (red) to GND |
| GPIO23 | J3-2 | – | – | shift button lighter (blue) to GND |

Header pins as on the ESP32 DevKitC: J2 is the header on the 3V3 side, J3 the one opposite; pin 1 of both is at
the antenna end.

Pins 2, 3 and 5 go **1:1** to the cockpit (2 to 2, 3 to 3, 5 to 5). The 10 µF from EN to GND lets the board be
flashed without holding BOOT. The bridge built here also has a BOOT button from GPIO0 to GND in the housing wall,
because the board's own button is out of reach inside.

The bridge in its housing: USB panel socket with a short extension, test and BOOT buttons and the LED in the
walls, the serial cable through a cable gland:

<img src="docs/bridge-closed.jpg" alt="The ErgoBridge closed: USB socket, BOOT and green test button on the short side, the panel LED in the long side" width="560">

Opened, turned to match the pin positions in the table and the checklist: the ESP32 on female headers on a perfboard, the HW-027
above it with the 1 kΩ pull-up, the 10 µF bottom left, the serial cable through the gland on the left, the USB
extension coiled on the right:

<img src="docs/bridge-inside.jpg" alt="The ErgoBridge opened: ESP32 DevKitC on a perfboard, HW-027 MAX3232 module and 1 kOhm resistor above it, electrolytic capacitor bottom left, serial cable through a cable gland on the left, coiled USB extension on the right" width="700">

Why the resistor and pin 5: the original Daum PC cable, as measured, runs pins 2, 3 and 5 straight through and
feeds the PC's DTR (pin 4) through 4.8 kΩ onto the pin-2 line. The cockpit's output on pin 2 only pulls the line
down, towards its ground on pin 5; the high level has to come from the PC side. Here the 1 kΩ from the ESP32's
5 V pin takes DTR's place. Without the pull-up nothing arrives from the cockpit, and without pin 5 the cockpit
has no common ground with the bridge and doesn't answer at all (tested on 2026-12-06). A bare 3.3 V TTL
connection without the MAX3232 doesn't work either.

- Check the cut cable with a multimeter (continuity) – wire colours of serial cables aren't standardised, and
  some cables only wire unusual pins (one tested here had pins 2 and 6). Pin numbers, looking at the male
  connector's pins with the wide row on top: pin 1 top left, pin 5 top right, pin 6 bottom left, pin 9 bottom
  right (from the solder side it is mirrored – the easy way to swap pins 2 and 3). Insulate the unused wires one
  by one; pins 2, 3 and 5 are used.
- Check with power on, before plugging into the cockpit: pin 3 about −5 V and pin 2 about +4.5 V against the
  bridge's GND (pin 2 is the 1 kΩ pull-up against the receiver's ~5 kΩ input). Swapped values mean pins 2 and 3
  are swapped. Pin 3 at about +2.5 V with nothing plugged in: the MAX3232 module has no GND. With the cockpit
  plugged in, pin 3 near +5 V means pins 2 and 3 are swapped in the cable: the cockpit's output is driving pin 3.
- Before the first power-up: the continuity and short-circuit checklist [docs/checklist.md](docs/checklist.md),
  printable as [docs/checklist.html](docs/checklist.html) (A4, boxes to tick, fields for measured values).
- MAX3232 modules label their TTL pins inconsistently (TXD/RXD from either side); swapped RX/TX does no harm,
  there is just no answer.
- Testing on a PC without the cockpit: leave out the MAX3232 and connect GPIO16/17 and GND straight to a 3.3 V
  USB-TTL adapter (TX to RX, RX to TX).

#### Alternative: behind the original Daum PC cable

The bridge can also take the PC's place at the end of the Daum cable. Then it needs a **male** DB9 and no 1 kΩ
(the cable has its 4.8 kΩ): T1OUT to pin 3, R1IN to pin 2, GND to pin 5, and the ESP32's 5 V pin to pin 4 (DTR).
Not tested.

## Test mode

A short press on the **test button** (GPIO12 to GND) moves on to the next mode; the console command `t` does
the same. The mode is not stored: after a restart the bridge is always in normal mode, so it can't stay in a
test mode at the cockpit by mistake.

| Mode | What the bridge does | LED (GPIO2) |
|---|---|---|
| Normal | talks to the cockpit on the RS232 port | steady with the cockpit answering, a short flash every 2 s without it |
| Test 1: simulator | a built-in simulated cockpit instead (8008, address 7; cadence around 88 rpm, pulse following the power, power settling on a new target after 2 s) – Bluetooth tests without the ergometer | slow blink (0.5 s on, 0.5 s off) |
| Test 2: signal test | sends 0x55 non-stop on pin 3 (a 4.8 kHz square wave for the scope) and checks what comes back on pin 2 | fast blink without an echo, steady with a good echo |

Press again after test 2 to return to normal. Switching is live: Bluetooth stays connected, and an app in
control keeps its target power.

**Loopback check:** jumper pins 2 and 3 of the bridge's DB9 and select test 2. The LED goes steady after about
a second when everything the bridge sends comes back unchanged – transmit and receive path through the MAX3232
and the pull-up are fine. Without the jumper the console counts about 960 "wrong bytes" per second: the pull-up
holds pin 2 positive, which the receiver reads as a continuous break.

The console prints the mode with every status line and, in test 2, the echo result every 2 s:
```
mode: test 2: signal test (0x55, loopback 2-3)
signal test: echo OK (5770 good, 0 wrong bytes so far)
```

## Loop test on a PC

`tools/cockpit_sim.py` plays the Daum cockpit on a PC COM port. With it the whole chain can be tested without
the ergometer: app → Bluetooth → bridge → RS232 → PC and back.

![Loop test wiring: PC with ErgoWattControl, console and cockpit simulator; USB and Bluetooth to the bridge; bridge DB9 through a gender changer and a null-modem cable to COM1](docs/loop-test.svg)

In short: connect bridge → female/female gender changer → **null-modem** cable → PC COM
port, power the bridge by USB from the same PC, then run `python tools/cockpit_sim.py COM1` and connect the app.
`unknown bytes` in the simulator's summary must stay 0.

The full procedure, the expected output, troubleshooting and a scripted run: [docs/loop-test.md](docs/loop-test.md).

## Build

[PlatformIO](https://platformio.org/) (VS Code extension or `pip install platformio`):

```
pio run -e esp32 -t upload       # the bridge: real cockpit on UART2, test mode by button or console
pio run -e esp32-sim -t upload   # the same, but starting in test 1 (simulator) - for a board without MAX3232
pio device monitor               # 115200 baud; "w 150" sets 150 W, "s" prints the status, "t" = next mode
pio test -e native               # unit tests on the PC (needs gcc/g++ on the PATH)
```

Step by step, how flashing works and what to do when it fails: [docs/flashing.md](docs/flashing.md).

On Windows another `gcc` early on the PATH (e.g. Free Pascal's) breaks the native tests with
"stdio.h: No such file or directory"; put MSYS2's `C:\msys64\ucrt64\bin` first.

## License

MIT, see [LICENSE](LICENSE).
