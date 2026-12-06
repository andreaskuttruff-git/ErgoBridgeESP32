# ErgoBridge – continuity and short-circuit check

Printable version (A4, with boxes to tick and fields for measured values): open [checklist.html](checklist.html) in a browser and print it. On GitHub use *Raw* → save → open.

For the bridge as built ([wiring-as-built.svg](wiring-as-built.svg)): ESP32 DevKitC on female headers, one HW-027 module, 1 kΩ pull-up from V5 to DB9 pin 2, DB9 pins 2, 3 and 5 to the cockpit. ESP32 removed · no power · diode pulled (except part D) · measure at the female headers or the solder points underneath. Header row 1 counts from CLK, row 2 from V5 (ESP32 DevKitC, 38 pins).

| Signal | Position | Signal | Position | Signal | Position |
|---|---|---|---|---|---|
| G2 | row 1, 5th | G17 | row 1, 9th | GND | row 2, 6th |
| G0 | row 1, 6th | V5 | row 2, 1st | EN | row 2, 18th |
| G16 | row 1, 8th | G12 | row 2, 7th | 3V3 | row 2, 19th |

## A. Continuity – must beep or show the value

| No | From | To | Expected |
|---|---|---|---|
| **Supply** | | | |
| A1 | 3V3 | + module A | continuity |
| A2 | GND | − module A | continuity |
| A3 | V5 | R1IN module A (arrow to the chip, side of pin 1) | about 1 kΩ |
| **Serial lines** | | | |
| A4 | G17 | T1IN module A | continuity |
| A5 | G16 | R1OUT module A | continuity |
| A6 | T1OUT module A | diode socket, anode side (→ DB9 pin 3) | continuity |
| A7 | R1IN module A | diode socket, cathode side (→ DB9 pin 2) | continuity |
| A8 | diode socket, anode side | DB9 pin 3 | continuity |
| A9 | diode socket, cathode side | DB9 pin 2 | continuity |
| A10 | DB9 pin 5 | GND | continuity |
| **Panel** | | | |
| A11 | G2 | LED header pin 1 | about 100 Ω |
| A12 | LED header pin 2 | GND | continuity |
| A13 | G0 | BOOT header pin 1 | continuity |
| A14 | BOOT header pin 2 | GND | continuity |
| A15 | G12 | test header pin 1 | continuity |
| A16 | test header pin 2 | GND | continuity |
| A17 | EN | capacitor + (at its solder point) | continuity |
| A18 | capacitor − | GND | continuity |

## B. Short circuit – must NOT beep

| No | Between | And | Expected |
|---|---|---|---|
| **Supply** | | | |
| B1 | 3V3 | GND | rises, ends in the kΩ range (module capacitors) |
| B2 | V5 | 3V3 | no beep (several kΩ) |
| B3 | V5 | GND | about 6 kΩ (1 kΩ + the receiver's input), no beep |
| **Signals against the supply** | | | |
| B4 | G16 · G17 · G2 · G0 · G12 | 3V3 | open (each one) |
| B5 | G16 · G17 · G2 · G0 · G12 | GND | open (each one) |
| B6 | EN | GND | short beep (capacitor charging), then rising |
| **Neighbouring header contacts** | | | |
| B7 | G16 | G17 · G4 | open |
| B8 | G17 | G5 | open |
| B9 | G2 | G0 · G15 | open |
| B10 | G12 | G14 · GND | open |
| **RS232 side** | | | |
| B11 | diode socket, anode side | diode socket, cathode side (no diode) | open |
| B12 | T1OUT module A | R1IN module A (neighbouring pads) | open |
| B13 | T1OUT module A | 3V3 · GND · V5 | open |
| B14 | R1IN module A | 3V3 | open |
| B15 | R1IN module A | GND | about 5 kΩ (inside the receiver, fine) |
| B16 | DB9 pin 5 | pin 3 | open |

## C. Visual check

| No | Item |
|---|---|
| C1 | Underside: no bare wires touching each other |
| C2 | No solder bridges, especially between the two diode socket contacts and between R1IN and T1OUT on module A |
| C3 | The module doesn't touch the ESP32's underside |
| C4 | The diode's legs touch no other pin |
| C5 | Electrolytic capacitor: minus stripe to GND |
| C6 | DB9: pins 2, 3 and 5 wired 1:1 (2 to 2, 3 to 3, count from the solder side mirrored); all other wires insulated one by one |

## D. Diode (diode test, inserted)

| No | Measurement | Expected |
|---|---|---|
| D1 | Red on T1OUT A, black on R1IN A | 0.5–0.7 V |
| D2 | The other way round | OL |
| D3 | Ring (cathode) on the R1IN / pin 2 side | visual |

## E. First power

| No | Measurement | Expected |
|---|---|---|
| E1 | Without the ESP32: 3.3 V from a lab supply on 3V3/GND; current limit if the supply has one, otherwise watch its meter | a few mA |
| E2 | DB9 pin 3 (T1OUT A) against GND | about −5 to −6 V |
| E3 | DB9 pin 2 (R1IN A) against GND | about 0 V (V5 is not powered yet) |
| E4 | With the ESP32, USB power only: pin 3 / pin 2 again | about −5 V / +4.5 V |

E4: pin 2 is the 1 kΩ from V5 against the receiver's ~5 kΩ input, so a little below 5 V. Pin 3 positive and pin 2 negative means pins 2 and 3 are swapped at the DB9. Pin 3 at about +2.5 V with nothing plugged in: check the module's GND (A2). Never power from the lab supply and USB at the same time. Put the ESP32 on only after part E1–E3.
