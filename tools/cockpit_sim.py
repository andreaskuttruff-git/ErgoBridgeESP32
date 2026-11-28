"""Daum cockpit simulator on a PC COM port - the bridge's counterpart for a full loop test without the ergometer.

Wiring: bridge DB9 (male) -> F/F gender changer -> null-modem cable -> PC COM port. Pull the protection diode on the
bridge first (the PC drives pin 2 actively), and power the bridge by USB from the same PC (common ground).

    python tools/cockpit_sim.py COM1

Answers the commands the bridge uses like an ergo_bike 8008 TRS (address 7): Reset/Check/Get_Version, program 0,
Set_Watt, Run_Data. The power follows a new target after 2 s, like the real cockpit. Port of
lib/daum/src/SimulatedCockpit.cpp; needs pyserial.
"""

import math
import sys
import time

import serial

ADDRESS = 7
COCKPIT_TYPE = 40  # 8008
RESPONSE_TIME = 2.0
REQUEST_LENGTH = {0x11: 1, 0x10: 2, 0x73: 2, 0x23: 3, 0x21: 2, 0x22: 2, 0x51: 3, 0x40: 2}
NAMES = {0x11: "Check_Address", 0x10: "Check_Cockpit", 0x73: "Get_Version", 0x23: "Set_Program",
         0x21: "Start", 0x22: "Stop", 0x51: "Set_Watt", 0x40: "Run_Data"}


class Cockpit:
    def __init__(self):
        self.start = time.monotonic()
        self.last = self.start
        self.program = 0
        self.watt_steps = 20
        self.target_steps = 20
        self.target_since = self.start
        self.rpm = 88
        self.pulse = 110
        self.seconds = 0.0
        self.distance_km = 0.0
        self.energy_kj = 0.0

    def advance(self):
        now = time.monotonic()
        dt = now - self.last
        self.last = now
        if self.watt_steps != self.target_steps and now - self.target_since >= RESPONSE_TIME:
            self.watt_steps = self.target_steps
            log(f"power now {self.watt_steps * 5} W")
        t = now - self.start
        self.rpm = round(88 + 4 * math.sin(t / 7.0) + 2 * math.sin(t / 1.3))
        wanted = 90 + self.watt_steps * 5 // 4
        self.pulse += (wanted > self.pulse) - (wanted < self.pulse)
        if 0 < dt < 10:
            self.seconds += dt
            self.distance_km += 30.0 / 3600.0 * dt
            self.energy_kj += self.watt_steps * 5 * dt / 1000.0

    def answer(self, r):
        self.advance()
        c = r[0]
        if c == 0x11:
            return bytes([c, ADDRESS])
        if c == 0x10:
            return bytes([c, ADDRESS, 0x2A])
        if c == 0x73:
            return bytes([c, ADDRESS] + [0] * 8 + [COCKPIT_TYPE])
        if c == 0x23:
            self.program = r[2]
            return bytes([c, ADDRESS, r[2], 0])
        if c in (0x21, 0x22):
            return bytes([c, ADDRESS, 1])
        if c == 0x51:
            if r[2] != self.target_steps:
                self.target_since = time.monotonic()
                log(f"Set_Watt {r[2] * 5} W")
            self.target_steps = r[2]
            return bytes([c, ADDRESS, r[2]])
        if c == 0x40:
            d = [0] * 19
            distance, seconds, energy = int(self.distance_km * 10), int(self.seconds), int(self.energy_kj * 10)
            d[0], d[1], d[2] = c, ADDRESS, self.program
            d[4] = 0x81
            d[5], d[6], d[7] = self.watt_steps, self.rpm, 30
            d[8], d[9] = distance & 0xFF, distance >> 8
            d[10], d[11] = seconds & 0xFF, seconds >> 8
            d[12], d[13] = energy & 0xFF, energy >> 8
            d[14], d[16] = self.pulse, 14
            return bytes(d)
        return b""


def log(text):
    print(f"[{time.strftime('%H:%M:%S')}] {text}", flush=True)


def main():
    port = sys.argv[1] if len(sys.argv) > 1 else "COM1"
    duration = float(sys.argv[2]) if len(sys.argv) > 2 else 0  # 0 = until Ctrl+C
    s = serial.Serial(port, 9600, timeout=0.05)
    cockpit = Cockpit()
    counts, junk = {}, 0
    last_summary = time.monotonic()
    log(f"cockpit simulator on {port} (address {ADDRESS}, type 8008)")
    end = time.monotonic() + duration if duration else None
    try:
        while end is None or time.monotonic() < end:
            b = s.read(1)
            if b:
                c = b[0]
                if c not in REQUEST_LENGTH:
                    junk += 1
                    continue
                request = b + s.read(REQUEST_LENGTH[c] - 1)
                if len(request) < REQUEST_LENGTH[c]:
                    junk += len(request)
                    continue
                counts[c] = counts.get(c, 0) + 1
                if c != 0x40 and c != 0x51:
                    log(f"{NAMES[c]} {request.hex(' ')}")
                time.sleep(0.01)  # the real cockpit takes a moment too
                s.write(cockpit.answer(request))
            if time.monotonic() - last_summary >= 5:
                last_summary = time.monotonic()
                summary = ", ".join(f"{NAMES[k]} {v}" for k, v in sorted(counts.items()))
                log(f"requests: {summary or 'none'}; unknown bytes {junk}; "
                    f"{cockpit.watt_steps * 5} W {cockpit.rpm} rpm {cockpit.pulse} bpm")
    except KeyboardInterrupt:
        pass
    finally:
        s.close()


if __name__ == "__main__":
    main()
