# Flashing the ErgoBridge

How to put a new firmware on the bridge, and what happens while it is flashed.

## What you need

- **USB cable** from the PC to the ESP32's Micro-USB socket. It must be a data cable, not a charge-only one. The cable
  also powers the bridge, so no separate power supply is needed while flashing.
- **CP210x driver** (Silicon Labs "CP210x Universal Windows Driver"). Once it is installed, the board shows up in the
  Device Manager as *Silicon Labs CP210x USB to UART Bridge (COMx)*; on the bench PC that is **COM4**.
- **PlatformIO**: the VS Code extension, or `pip install platformio`. The command-line tool is then
  `%USERPROFILE%\.platformio\penv\Scripts\pio.exe`, if `pio` is not on the PATH.

The cockpit can stay plugged in or not; flashing does not touch the RS232 side.

## Flash

From the repository folder:

```
pio run -e esp32 -t upload --upload-port COM4
```

**Always name the environment.** `default_envs` in `platformio.ini` is `esp32-sim`, so a bare `pio run -t upload`
flashes the simulator firmware, which starts in test 1 (simulated cockpit) instead of talking to the cockpit.

| Environment | Starts in | For |
|---|---|---|
| `esp32` | normal: the cockpit on UART2 | the finished bridge |
| `esp32-sim` | test 1: simulated cockpit | a bare board without MAX3232 and cockpit |

Both builds contain all modes; the test button or the console command `t` switches between them at any time. Only the
start mode differs.

A successful run ends with `Hash of data verified.`, `Hard resetting via RTS pin...` and `[SUCCESS]`.

## Check

Open the console at 115200 baud (`pio device monitor -p COM4`, or any serial terminal). Within 10 s the status
block appears:

```
mode: normal (cockpit)
memory: heap 194536 free (min 194380), largest block 110580, cockpit stack 3640 unused
ble: 0 connected, no app in control
cockpit: not connected, target 100 W
```

- `mode: normal (cockpit)` confirms the `esp32` build.
- Without a cockpit: `cockpit: not connected`, and the LED gives a short flash every 2 s.
- With the cockpit: watts, rpm and pulse in the last line, and the LED lights steadily.

Close the monitor before the next upload. Only one program can hold the COM port at a time.

## Scripted use (no interactive terminal)

For a script or an AI assistant that runs commands without a terminal to type into. In PowerShell:

```powershell
# the bridge's COM port (the CP210x), instead of assuming COM4
$port = (Get-CimInstance Win32_SerialPort | Where-Object Description -match 'CP210x').DeviceID

# PlatformIO, whether or not pio is on the PATH
$pio = "$env:USERPROFILE\.platformio\penv\Scripts\pio.exe"

# flash, run from the repository folder; succeeded if the output ends with [SUCCESS]
& $pio run -e esp32 -t upload --upload-port $port

# read the console for a few seconds, ask for the status, and return
$p = New-Object System.IO.Ports.SerialPort $port, 115200
$p.Open(); Start-Sleep 3; $p.Write("s`n"); Start-Sleep 1; $p.ReadExisting(); $p.Close()
```

- `$port` empty: the board is not connected or the driver is missing. Stop and ask.
- `pio device monitor` does not suit this: it waits for keyboard input and never returns.
- The upload takes about 30 s, the first build a few minutes longer; allow for that in timeouts.

**Only a person can do these.** A script stops here and asks for them:

- installing the CP210x driver;
- plugging the USB cable in, swapping it, or fixing a loose contact;
- holding BOOT when "Failed to connect" appears;
- pulling or inserting the protection diode;
- pressing the test button on the bridge.

## How it works

`pio run -t upload` compiles the firmware and hands it to **esptool**, which talks to the ROM bootloader built into
the ESP32 chip over the USB serial port.

1. **Into the bootloader.** The ESP32 decides at reset what to start: with GPIO0 (the BOOT button) low it starts the
   serial bootloader, otherwise the firmware. The CP210x's DTR and RTS lines drive EN (reset) and GPIO0 through two
   transistors on the DevKitC. esptool toggles them so the chip resets while GPIO0 is held low; nobody has to press a
   button. The 10 µF from EN to GND delays the end of the reset a little, so GPIO0 is reliably low by the time the chip
   samples it. Without that capacitor many boards need BOOT held down during "Connecting...".
2. **Write.** esptool raises the speed to 460800 baud and writes four parts into the 4 MB flash: the second-stage
   bootloader at 0x1000, the partition table at 0x8000, `boot_app0` at 0xe000 (which of the app slots to start), and
   the application (about 620 kB, sent compressed) at 0x10000. The firmware stores no settings of its own, so
   nothing is lost.
3. **Verify.** The chip computes a hash of what it wrote and esptool compares it with the file: `Hash of data
   verified`.
4. **Start.** A pulse on RTS resets the chip with GPIO0 high, and the new firmware starts. The previous firmware is
   overwritten; going back means flashing the older commit.

**GPIO12, the test button,** is a strapping pin as well: at reset it selects the flash voltage (low = 3.3 V, the
correct one). Its internal pull-down keeps it low, and the button only ever pulls it to GND, so pressing it during
a reset is harmless. Never add a pull-up resistor to it: the chip would then pick 1.8 V and fail to boot.

## When it does not work

| Symptom | Cause, fix |
|---|---|
| No COMx in the Device Manager, or "USB device not recognized" | charge-only cable, loose plug or extension, or the CP210x driver missing |
| `could not open port 'COM4'`, access denied | another program holds the port (serial monitor, terminal); close it |
| `Failed to connect to ESP32: No serial data received` | the auto-reset did not reach the bootloader: hold BOOT, start the upload, let go once "Writing" appears |
| Upload breaks off in the middle | poor cable or USB hub; plug straight into the PC, try `--upload-speed 115200` |
| Console shows `mode: test 1: simulated cockpit` after a reset | the `esp32-sim` build is on the board; flash again with `-e esp32` |
| Console shows garbage | the terminal is not at 115200 baud |
