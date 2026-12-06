# Loop test on a PC

Tests the whole chain without the ergometer: app → Bluetooth → bridge → RS232 → simulated cockpit, and the readings
back the same way. One Windows PC plays both ends. `tools/cockpit_sim.py` answers on the PC's COM port like a Daum
ergo_bike 8008 TRS.

![Loop test wiring: PC with ErgoWattControl, console and cockpit simulator; USB and Bluetooth to the bridge; bridge DB9 through a gender changer and a null-modem cable to COM1](loop-test.svg)

## What you need

- A PC with a real COM port (DB9 male) or a USB-RS232 adapter, and **Bluetooth LE** in central role (see
  [What the app side needs](../README.md#what-the-app-side-needs); `tools/bt-diagnose.ps1` checks it).
- A **null-modem cable**, which crosses pins 2 and 3, and a **female/female gender changer** for the bridge's male DB9.
  A straight 1:1 cable does not work.
- The USB cable for the bridge, plugged into **the same PC**.
- Python with `pyserial`. The Python that comes with PlatformIO has it:
  `%USERPROFILE%\.platformio\penv\Scripts\python.exe`.
- ErgoWattControl, for the Bluetooth part.

## Procedure

1. **Pull the protection diode.** Through the null-modem cable the PC holds the bridge's pin 2 at −12 V when idle.
   The diode would then conduct from pin 3 to pin 2 all the time and pull the bridge's transmit line down. Nothing
   breaks, but the simulator receives nothing usable.
2. **Connect:** bridge DB9 → gender changer → null-modem cable → PC COM port.
3. **USB from the same PC.** That gives the common ground even if the gender changer or the null-modem cable doesn't
   carry pin 5.
4. **Check the firmware:** the console (COM4, 115200 baud) must show `mode: normal (cockpit)`. If it shows
   `test 1: simulated cockpit`, press the test button until the mode is normal, send `t` on the console, or flash with
   `-e esp32` ([flashing.md](flashing.md)).
5. **Start the simulator:**
   ```
   python tools/cockpit_sim.py COM1        # until Ctrl+C
   python tools/cockpit_sim.py COM1 900    # or for 900 s
   ```
   Within a few seconds the bridge sets the cockpit up:
   ```
   [12:49:24] Check_Address 11
   [12:49:24] Get_Version 73 07
   [12:49:24] Set_Program 23 07 00
   [12:49:25] Start 21 07
   ```
   On the bridge the LED goes steady, and the status shows `cockpit: 100 W (target 100, max 800) 94 rpm ...`.
6. **Power from the console (without the app):** `w 150` on the bridge console. The simulator logs
   `Set_Watt 150 W`, and 2 s later `power now 150 W`. The real cockpit also takes about 2 s.
7. **Power from the app:**
   1. Start ErgoWattControl and choose "Bluetooth smart trainer (FTMS)".
   2. The app log shows `ErgoBridge connected (ErgoBridge mit Cockpit 8008: max. 800 W)`.
   3. The bridge status shows `ble: 1 connected, connection 0 in control`.
   4. Change the power in the app. Each step appears in the simulator as a `Set_Watt` line.
8. **Disconnect:** stop the simulator. Within a few seconds the bridge reports
   `Cockpit not answering (no answer) - retrying every 3 s`, and the app shows the cockpit as not answering.
9. **Before the cockpit:** the diode is optional there, put it back only if you want it. Check pin 3 about −5 V and
   pin 2 about +4.5 V against the bridge's GND, with USB power and nothing plugged in.

## Reading the result

Every 5 s the simulator prints a summary:
```
[12:50:49] requests: Check_Address 2, Start 1, Set_Program 1, Run_Data 189, Set_Watt 27, Get_Version 1; unknown bytes 0; 100 W 87 rpm 115 bpm
```
- `Run_Data` grows by about 11 every 5 s: the bridge polls the cockpit continuously.
- `Set_Watt` counts every power command, from the console and from the app.
- **`unknown bytes` must stay 0.** Anything else means bytes that arrive corrupted: wiring, levels or ground.

The bridge's status block (every 10 s, or `s`) also shows the memory. Over a long run, `heap ... free` must not keep
falling.

## When it does not work

| Symptom | Cause, fix |
|---|---|
| The simulator logs nothing, the bridge says "not answering" | straight cable instead of null-modem; diode still in; wrong COM port; bridge not in `normal` mode |
| The simulator logs commands, the bridge still says "not answering" | the answers don't reach the bridge: no common ground (bridge powered from elsewhere), or the PC's pin 3 is not reaching the bridge's pin 2 |
| `unknown bytes` above 0 | poor contact in the plug chain, or a ground problem |
| `could not open port 'COM1'` | another program has the port open, or the simulator is already running |
| App: "no FTMS trainer found" | the PC's Bluetooth has no LE central role; run `tools/bt-diagnose.ps1` |
| The app connects but the power doesn't change | another app has control (`connection N in control`); close it |

## Semi-automatic test with ErgoWattControl

The whole chain including Bluetooth. A script, or Claude, does everything on the serial side. A person operates the
app, because ErgoWattControl has no remote control: its only start options are `--demo` (no trainer at all; don't
use it here) and `--main`.

| Who | Does |
|---|---|
| Script / Claude | starts the simulator, checks that the bridge has the cockpit, reads all logs at the end and judges the result |
| Person | pulls the diode, connects the cables, starts the app, connects it, changes the power, says when done, puts the diode back if wanted |

1. **Person:** pull the diode and connect as in the wiring above.
2. **Script:** start the simulator for long enough, e.g. 15 minutes, in the background. Wait about 6 s, then check
   that its log shows the setup (`Check_Address`, `Get_Version`, `Set_Program`, `Start`). Note the start time.
3. **Person:**
   1. Start ErgoWattControl normally.
   2. Choose "Bluetooth smart trainer (FTMS)".
   3. Change the power a few times, e.g. 120 W, then 150 W, then back to 100 W.
   4. Say when done.

   A training program from the app works as well: it changes the power by itself.
4. **Script:** read the three sources and stop the simulator:
   ```powershell
   # simulator: the setup and every power command, without the 5 s summaries; then the last summary
   Get-Content "$env:TEMP\cockpit_sim.log" | Where-Object { $_ -notmatch 'requests:' }
   Get-Content "$env:TEMP\cockpit_sim.log" -Tail 1

   # bridge: status block
   $p = New-Object System.IO.Ports.SerialPort COM4, 115200
   $p.Open(); Start-Sleep 1; $p.Write("s`n"); Start-Sleep 1; $p.ReadExisting(); $p.Close()

   # app: its log, the last lines
   Get-Content "$env:APPDATA\ErgoWattControl\ErgoWattControl.log" -Tail 10
   ```
5. **Judge:** the test has passed when all of these hold:

   | Source | Expected |
   |---|---|
   | App log | since the start time, `Bluetooth: ErgoBridge connected (ErgoBridge mit Cockpit 8008: max. 800 W)` |
   | Bridge | `ble: 1 connected, connection 0 in control`, `cockpit:` with the last power set in the app |
   | Simulator | a `Set_Watt` line for each change in the app (ramps arrive as several steps), each followed about 2 s later by `power now ... W` |
   | Simulator summary | `unknown bytes 0` |
   | Bridge memory | `heap ... free` about the same as before the test |

   If the app log says `ErgoBridge: Cockpit-Typ noch unbekannt, max. 400 W`, the app connected before the bridge had
   the cockpit. That is harmless: as soon as the cockpit answers, the log follows with
   `ErgoBridge reports the cockpit connected`.
6. **Person:** put the diode back if wanted (optional at the cockpit).

The run on 2026-11-29 for reference. Right after connecting, the app set 100 W. The change to 120 W came as 105,
115, 120. Then 150 W, then back down to 100 W. 27 `Set_Watt` commands in all, `unknown bytes 0`, heap unchanged at
about 194 KB.

## Scripted run (no interactive terminal)

In PowerShell, from the repository folder:

```powershell
$py = "$env:USERPROFILE\.platformio\penv\Scripts\python.exe"
# the simulator in the background, its output in a file
Start-Process $py -ArgumentList 'tools\cockpit_sim.py', 'COM1', '120' -NoNewWindow -RedirectStandardOutput "$env:TEMP\cockpit_sim.log"

# bridge console: status, set 150 W, status again
$p = New-Object System.IO.Ports.SerialPort COM4, 115200
$p.Open(); Start-Sleep 8; $p.Write("s`n"); Start-Sleep 1; $p.ReadExisting()
$p.Write("w 150`n"); Start-Sleep 5; $p.Write("s`n"); Start-Sleep 1; $p.ReadExisting(); $p.Close()

Get-Content "$env:TEMP\cockpit_sim.log"
```

A pass shows these:
- the bridge reports `cockpit: 150 W (target 150, ...)`;
- the simulator log has `Set_Watt 150 W` and `power now 150 W`;
- every summary line has `unknown bytes 0`.

Only a person can do these:
- pulling and inserting the diode;
- connecting the cables;
- starting the app and changing the power in it.

A script stops and asks for these.
