# ErgoBridge

ESP32 firmware that connects to the RS232 port of a **daum electronic ergo_bike** cockpit (developed on an
ergo_bike 8008 TRS) and offers the bike as a standard **Bluetooth LE smart trainer** (Fitness Machine
Service, FTMS). Training apps, starting with [ErgoWattControl](https://github.com/andreaskuttruff-git/ErgoWattControl)
and later Zwift, Rouvy, Kinomap, MyWhoosh or TrainerRoad, can then read power, cadence and heart rate and set
the brake power.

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
| M4 | RS232 hardware (MAX3232) on the real cockpit | built, loop test through a PC COM port passed; real cockpit next |
| M5 | Real rides, reconnect tests | |
| M6 | Simulation mode (grade → power) for Zwift & co. | |

## Bluetooth

The bridge advertises as **ErgoBridge** with these services:

| Service | Content |
|---|---|
| Fitness Machine 0x1826 | Indoor Bike Data (speed, cadence, distance, power, heart rate, time; 1 Hz), Supported Power Range (25 W … cockpit maximum, 5 W steps), Control Point: Request Control, Reset, **Set Target Power**, Start, Stop/Pause; Fitness Machine Status |
| Cycling Power 0x1818 | power and crank revolutions (for watches and apps that only read CPS) |
| Heart Rate 0x180D | the cockpit's pulse, when it has one |
| Device Information 0x180A | manufacturer, model, firmware version |
| ErgoBridge status `c7b6d000-4e2a-4f69-9a5e-2d0e8b3f1a01` | characteristic `c7b6d001-…`: version, cockpit connected, cockpit type, max. watt, target limit, target watt |

Behaviour worth knowing:
- Only the connection that sent *Request Control* may set the power; others can read.
- When the controlling app disconnects, its target is kept for 10 s (app restart), then lowered to 80 W if it was higher. *Reset* lowers it to 80 W at once.
- While the cockpit isn't pedalled, the reported power is 0 W.
- Simulation mode (grade) and resistance levels are not supported yet.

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

- ESP32 dev board (ESP32-WROOM-32 / `esp32dev`)
- MAX3232 RS232 ↔ TTL converter for 3.3 V with **both drivers usable** (T1 for transmit, T2 for the pull-up).
  Many cheap DB9 modules only bring out channel 1; then T2 has to be soldered to the chip (T2OUT = pin 7,
  T2IN = pin 10). A two-channel module with pin headers and no DB9 is the easiest.
  **Or two one-channel mini modules** (e.g. HW-027, the 16 × 10 mm boards without DB9), as in the bridge built
  here: module A does transmit and receive, module B only replaces T2 – its T1IN to GND, its T1OUT through
  the 4.7 kΩ to pin 2, its receiver stays unused. Both on 3.3 V and GND.
- a serial cable with a **male** DB9 end, cut off (wires for pins 2 and 3 are enough), or a solder-type male DB9
- a 4.7 kΩ resistor
- recommended: a diode (1N4148, 1N4004 …) from pin 3 (anode) to pin 2 (cathode) – protects the cockpit's
  opto-coupler if pins 2 and 3 get swapped; best pluggable, it has to come out for the loop test on a PC
- 5 V USB power supply
- optional: a push button (test mode) from GPIO12 to GND, and an LED with series resistor from GPIO2 to GND
  (the firmware works without them)

### Wiring

![Wiring: USB power supply, ESP32, MAX3232 with 4.7 kOhm pull-up, male DB9 straight onto the cockpit](docs/wiring.svg)

The bridge plugs straight onto the cockpit's **female** DB9 connector (underside of the cockpit), checked on an
ergo_bike 8008 TRS:

| ESP32-WROOM-32 | MAX3232 | Cockpit DB9 | Purpose |
|---|---|---|---|
| 3V3 | VCC | – | supply: **3.3 V, not 5 V** – the ESP32 pins are not 5 V tolerant |
| GND | GND | – | ground of ESP32 and MAX3232 only; the cockpit gets no ground |
| GPIO17 (TX2) | T1IN → T1OUT | pin 3 | ESP32 transmits to the cockpit |
| GPIO16 (RX2) | R1OUT ← R1IN | pin 2 | cockpit transmits to the ESP32 |
| – | T2IN to GND → T2OUT | via **4.7 kΩ** to pin 2 | pull-up for the receive line, always on |

With two one-channel modules read the T2 row as module B: **T1IN to GND, T1OUT via 4.7 kΩ to pin 2**; the
three rows above are module A. The bridge built here, with test button, LED, BOOT button and the 10 µF on EN
(flashing without holding BOOT):

![Wiring as built: ESP32, two HW-027 modules, 4.7 kOhm pull-up, protection diode, male DB9, LED, BOOT and test button, 10 uF on EN](docs/wiring-two-modules.svg)

The same bridge in its housing: perfboard on standoffs, the ESP32 on female headers, the two HW-027 modules
beside it, the pluggable diode, USB panel socket with a short extension, test and BOOT buttons and the LED in
the walls, the serial cable through a cable gland:

<img src="docs/bridge-closed.jpg" alt="The ErgoBridge closed: USB socket, BOOT and green test button on the short side, the panel LED in the long side" width="560">

<img src="docs/bridge-in-housing.jpg" alt="The ErgoBridge in its housing" width="420">
<img src="docs/bridge-board.jpg" alt="The ErgoBridge board: ESP32 on female headers, the two HW-027 modules beside it, 4.7 kOhm and 100 Ohm resistors, pin headers for LED and buttons" width="420">

On the HW-027 the pads are marked with arrows, not names (measured at 3.3 V, against GND):

| Pad | Signal | Measured |
|---|---|---|
| arrow pointing away from the chip, on the side of chip pin 1 | T1OUT | about −5.5 V |
| arrow pointing to the chip, same side | R1IN | about 0 V (~5 kΩ to GND inside) |
| arrow pointing away from the chip, other side | R1OUT | about 3.3 V |
| arrow pointing to the chip, other side | T1IN | tied to GND: T1OUT goes to about +5.5 V |
| + / − | VCC / GND | |

Why the resistor: the original Daum PC cable, as measured, runs pins 2 and 3 straight through, feeds the PC's
DTR (pin 4) through 4.8 kΩ onto the pin-2 line and connects nothing else – only two wires reach the cockpit.
The cockpit's interface is probably opto-isolated: its output only pulls the receive line down (most likely
towards pin 3), the high level has to come from the PC side. Here the MAX3232's second driver takes DTR's place:
with T2IN tied to GND, T2OUT sits at about +5.5 V and pulls pin 2 up through the 4.7 kΩ. Without it nothing
arrives from the cockpit; a bare 3.3 V TTL connection without the MAX3232 doesn't work either.

- Check the cut cable with a multimeter (continuity) – wire colours of serial cables aren't standardised, and
  some cables only wire unusual pins (one tested here had pins 2 and 6). Pin numbers, looking at the male
  connector's pins with the wide row on top: pin 1 top left, pin 5 top right, pin 6 bottom left, pin 9 bottom
  right (from the solder side it is mirrored). Insulate the unused wires one by one; pin 5 (ground) stays free.
- Check with power on, before plugging into the cockpit: pin 3 about −6 V and pin 2 about +2.5 V against the
  bridge's GND (pin 2 is the pull-up against the receiver's ~5 kΩ input). Swapped values mean pins 2 and 3 are
  swapped.
- MAX3232 modules label their TTL pins inconsistently (TXD/RXD from either side); swapped RX/TX does no harm,
  there is just no answer.
- Testing on a PC without the cockpit: leave out the MAX3232 and connect GPIO16/17 and GND straight to a 3.3 V
  USB-TTL adapter (TX to RX, RX to TX).

#### Alternative: behind the original Daum PC cable

The bridge can also take the PC's place at the end of the Daum cable. Then it needs a **male** DB9 and no
resistor of its own (the cable has it): T1OUT to pin 3, R1IN to pin 2, T2OUT to pin 4 (DTR).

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

1. **Pull the protection diode** (if fitted between pins 2 and 3): the PC drives pin 2 itself, and the diode
   would short the two transmit lines.
2. Connect bridge DB9 → female/female gender changer → **null-modem** cable → PC COM port. A null-modem cable
   crosses pins 2 and 3; a straight cable doesn't work here.
3. Power the bridge by USB **from the same PC** – the cockpit cable has no ground, the common ground comes over
   USB.
4. Start the simulator (needs `pyserial`, e.g. the Python of PlatformIO):
   ```
   python tools/cockpit_sim.py COM1        # until Ctrl+C
   python tools/cockpit_sim.py COM1 900    # or for 900 s
   ```
5. Within a few seconds the bridge sets up the "cockpit" (address, type 8008, program 0, start) and polls it;
   the LED goes steady. Then connect an app (ErgoWattControl: device "Bluetooth smart trainer (FTMS)") and
   change the power.

The simulator logs every command except the polls, each Set_Watt, and a summary every 5 s:
```
[17:15:50] Check_Address 11
[17:15:50] Get_Version 73 07
[17:15:50] Set_Program 23 07 00
[17:15:50] Start 21 07
[17:17:07] Set_Watt 150 W
[17:17:09] power now 150 W
[17:17:12] requests: Check_Address 3, Start 1, Set_Program 1, Run_Data 186, Set_Watt 15, Get_Version 1; unknown bytes 0; 150 W 94 rpm 122 bpm
```
"unknown bytes" should stay at 0; anything else points to a wiring or level problem. Put the diode back before
going to the cockpit.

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
