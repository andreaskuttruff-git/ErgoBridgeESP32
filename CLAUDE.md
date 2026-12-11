# ErgoBridge - notes for Claude

ESP32 firmware that turns the RS232 cockpit of a Daum ergo_bike 8008 TRS into a Bluetooth LE smart trainer (FTMS,
Cycling Power, Heart Rate). Overview, wiring and test mode: [README.md](README.md). Flashing, checking and
troubleshooting, including commands for scripted use: [docs/flashing.md](docs/flashing.md). The whole chain without
the ergometer (app → Bluetooth → bridge → RS232 → simulated cockpit on a PC COM port), with wiring, expected output
and a scripted run: [docs/loop-test.md](docs/loop-test.md).

## Layout

- `src/main.cpp`: entry point. The cockpit task, the front panel (test button GPIO12, LED GPIO2, shift buttons GPIO22 heavier / GPIO23 lighter), the serial
  console (`w <watt>`, `s`, `t`, `m`/`b` weights and `G` start gear stored in NVS, `g`/`+`/`-` gear), the status block every 10 s.
- `src/BleBridge.*`: the BLE services (NimBLE).
- `lib/daum`: the cockpit protocol (`DaumCockpit`), the polling and power logic (`DaumBike`), and `SimulatedCockpit`.
- `lib/ftms`: FTMS encoding, and who is in control of the trainer (ERG or simulation mode).
- `lib/ride`: the simulation mode's ride model (gear table, gradient → power), a port of ErgoWattControl's
  `RouteSession`; `RiderSettings` = the Bluetooth layout of the settings characteristic. Its counterpart is
  `ErgoBridgeSetup/BridgeSettings.cs` in the ErgoWattControl repository (the tool ships with its setup): change both.
- `lib/panel`: the modes, button debouncing, echo check for the signal test, and the LED pattern.
- `test/test_*`: Unity tests for the four libraries; they run on the PC.
- `tools/cockpit_sim.py`: the simulated cockpit on a PC COM port, for a loop test without the bike.
- `tools/bt-diagnose.ps1`: checks Bluetooth LE support on a Windows PC.
- `docs/`: the wiring SVGs (`wiring*.svg`, `loop-test.svg`), the photos, `flashing.md`, `loop-test.md`, and the
  continuity and short-circuit checklist (`checklist.md`, printable `checklist.html`; keep both in step).

The PC app on the other end is ErgoWattControl, a separate repository.

## Build, flash, test

- Always name the environment. `default_envs` is `esp32-sim`, the simulator build. The bridge gets
  `pio run -e esp32 -t upload --upload-port <port>`.
- Native tests: `pio test -e native`. On Windows put `C:\msys64\ucrt64\bin` first on the PATH: another gcc found
  earlier (Free Pascal's) fails with "stdio.h: No such file or directory".
- Hardware-independent logic belongs in `lib/` with a native test, not in `main.cpp`.
- Unity is built without double precision: compare with `TEST_ASSERT_FLOAT_WITHIN`, not `..._DOUBLE_...`.
- After firmware changes that touch the cockpit or BLE path, run the loop test ([docs/loop-test.md](docs/loop-test.md)).
  It needs:
  - a null-modem cable to the PC's COM port;
  - USB from the same PC;
  - `python tools/cockpit_sim.py COM1`, using PlatformIO's Python, which has pyserial.

  With the app ([semi-automatic test](docs/loop-test.md#semi-automatic-test-with-ergowattcontrol)), the split is:
  you run the simulator and read the logs; the owner operates ErgoWattControl, which has no remote control.
  ErgoWattControl writes its log to `%APPDATA%\ErgoWattControl\ErgoWattControl.log`.

  A pass means `unknown bytes 0` in every summary of the
  simulator, and the bridge reporting the power that was set.

## Hardware facts that are easy to get wrong

- The cockpit gets DB9 pins 2, 3 and **5**, wired 1:1. Pin 5 is the common ground: without it the cockpit doesn't
  answer at all. (Until 2026-12-06 the docs said pin 5 stays free; that was wrong, the Daum PC cable wires it.)
- The pull-up is 1 kΩ from the ESP32's 5 V pin to pin 2 (R1IN). One HW-027 module; the second one that used to be
  the pull-up is gone.
- Against the bridge's GND, with nothing plugged in, pin 3 shows about −5 V and pin 2 about +4.5 V (the 1 kΩ against
  the MAX3232's ~5 kΩ input).
- GPIO12 is a strapping pin: no external pull-up, ever.
- After soldering on the board, the owner goes through [docs/checklist.md](docs/checklist.md) before power goes on.
  Measured faults so far: swapped pins 2/3 at the DB9 (twice; with the cockpit plugged in pin 3 then sits near +5 V),
  a loose USB contact, and the module's GND not connected (pin 3 at +2.5 V instead of −5 V).

## Working rules

- Commit messages in English.
- Commit and push only when asked.
- Physical steps belong to the owner: driver installs, cables, the buttons. Ask, don't work around.
