# Hardware guide

[Project guide](../README.md) · [Firmware setup](../firmware/README.md) · [Bench tests](testing.md)

Start with the battery, charger and buck-boost disconnected. The component list records this prototype. The photos alone cannot confirm a module’s actual protection thresholds, voltage setting or pin isolation.

## Bill of materials (per phone)

| Part | Quantity | Notes |
|---|---:|---|
| ESP32-C6 Super Mini | 1 | HESTORE 10051718, 4 MB flash |
| Samsung INR18650-35E | 1 | Unprotected, 3450 mAh advertised |
| 18650 holder | 1 | Secure, flat-top compatible |
| TP4056 USB-C | 1 | Check actual protection IC markings and limits |
| TPS63020 module | 1 | Measure 3.3 V at OUT before connection |
| INMP441 | 1 | I2S microphone |
| MAX98357A | 1 | I2S mono amplifier |
| 4 ohm 3 W speaker | 1 | 40 mm nominal |
| Momentary buttons | 2 | Green and red |
| Power switch | 1 | Rated for peak current |
| Green, blue, red LEDs | 1 each | Independent status |
| 330 ohm | 3 | LED current limiting |
| 100k ohm | 4 | Divider, mic data, transistor bias |
| 10k ohm | 1 | Mute transistor base |
| 2N3904 | 1 | Amplifier mute |
| 100 nF | 4 | Decoupling and ADC |
| 100 uF / 16 V | 1 | ESP supply |
| 470 uF / 16 V | 1 | Amplifier supply |
| Battery fuse | 1 | 2 A preliminary, validate rating |
| PCB, wires, PETG enclosure | as needed | Already available |

## Physical pin-level wiring diagram

![Pin-level wiring diagram matching the modules photographed for the first prototype](../images/tefi-pin-wiring.svg)

[Open the full-size wiring diagram](../images/tefi-pin-wiring.svg).

The ESP32 drawing is a component-side view with the USB-C connector at the right. The top header reads `7 6 5 4 3 2 1 0 RX TX`; the bottom reads `8 9 14 15 18 19 20 3V3 GND 5V`. TX is used as GPIO16 (mute), not UART. The other on-board pads are not used in this design.

The photographed TP4056 board has four pads along the left edge, USB-C at right: from top to bottom `OUT-`, `B-`, `B+`, `OUT+`. The TPS63020 breakout has separate `VIN`/`GND` and `OUT`/`GND` pad pairs. Use the printed labels rather than physical position if the board is rotated or differs. It has voltage-selection markings; do not assume the selected output is 3.3 V. Verify the setting and measure the output before connecting the ESP or microphone.

The diagram is a proposed connection plan matched to the photographs and current firmware; it has not been electrically validated. For initial bench tests use ESP USB power, power the mic from the ESP 3V3 output, and use an appropriate separate current-limited amplifier supply with a common ground. Disconnect the external 3V3 regulator and leave the cell circuit isolated while programming over USB.

## Power wiring

> Treat this as a reference circuit for engineering review. The [CPSC warns against consumer use of loose 18650 cells](https://www.cpsc.gov/Newsroom/News-Releases/2021/CPSC-Issues-Consumer-Safety-Warning-Serious-Injury-or-Death-Can-Occur-if-Lithium-Ion-Battery-Cells-Are-Separated-from-Battery-Packs-and-Used-to-Power-Devices). Keep the cell out of the bench prototype and away from children. Use a current-limited bench supply for voltage and shutdown tests.


```mermaid
flowchart TD
 B[Cell positive] --> F[Fuse near cell] --> BP[TP4056 B+]
 BN[Cell negative] --> BM[TP4056 B-]
 USB[5 V USB] --> CH[TP4056 charger and protection]
 BP --- CH
 BM --- CH
 CH --> OP[OUT+]
 CH --> OM[OUT- common ground]
 OP --> SW[Power switch]
 SW --> R[TPS63020 VIN+]
 SW --> A[MAX98357A VIN]
 SW --> D[Battery divider]
 R --> V[3.3 V rail]
 V --> E[ESP32 3V3 after verification]
 V --> M[INMP441 VDD]
 OM --> G[All electronics grounds]
```

Connect battery only to B+ and B−; connect all downstream grounds to OUT−, never bypass protection by joining B− and OUT− externally. Verify markings with a meter: some seller images incorrectly label OUT+. Set regulator to 3.3 V before attaching electronics. Verify the exact Super Mini regulator permits external 3V3 injection or isolate it first. Leave onboard B+/B− unused. Never connect USB programming and external 3.3 V simultaneously without verified isolation. Do not feed cell voltage into 3V3. The 5V pin is not a suitable input for a raw cell.

This prototype has no separate undervoltage cutoff. A protection board can disconnect below the cell's specified discharge limit. The battery monitor is **disabled by default**. When enabled with a calibrated divider, the firmware requests deep sleep after five consecutive filtered readings at or below 3.0 V. The amplifier, regulator and divider can still draw current. Turn off and recharge promptly. This is a supervised prototype only. A fuse does not fix low-voltage or temperature protection. For unattended/child use, use a properly engineered cell protection and temperature-monitored charging system. TP4056 has no proper load sharing: switch off before charging. Never charge damaged cells or leave prototype charging unattended. Verify charge current, termination voltage and temperature.

## Signal wiring

Use the GPIO numbers printed on the board. TX is GPIO16; RX is GPIO17.

| ESP32 | Peripheral |
|---|---|
| GPIO19 | INMP441 SCK + MAX98357A BCLK |
| GPIO18 | INMP441 WS + MAX98357A LRC |
| GPIO20 | INMP441 SD |
| GPIO14 | MAX98357A DIN |
| GPIO16/TX | mute transistor base via 10k |
| GPIO1 | call button to GND |
| GPIO2 | end button to GND |
| GPIO6 | 330 ohm then green LED anode |
| GPIO7 | 330 ohm then blue LED anode |
| GPIO3 | 330 ohm then red LED anode |
| GPIO0 | battery divider midpoint |
| 3V3 | mic VDD |
| GND | mic GND, L/R, LED cathodes, amp GND |

```mermaid
flowchart LR
 E[ESP32-C6] -->|GPIO19 BCLK| M[INMP441]
 E -->|GPIO18 WS| M
 M -->|SD GPIO20| E
 E -->|GPIO19 BCLK| A[MAX98357A]
 E -->|GPIO18 LRC| A
 E -->|GPIO14 DIN| A
 E -->|GPIO16 via NPN| A
 A -->|SPK+ and SPK-| S[4 ohm speaker]
```

Do not ground either speaker terminal (bridge output). Leave GAIN at module default. Use mic left slot, two 32-bit I2S slots, 16 kHz. Add 100k SD-to-GND if absent on microphone board. Place 100nF at mic VDD, 100uF + 100nF at ESP 3V3, 470uF + 100nF at amp VIN. Electrolytic positive to supply. Keep speaker current returns away from mic wiring.

Mute circuit: GPIO16 -> 10k -> 2N3904 base, 100k base to ground, emitter to ground, collector to amplifier SD. HIGH mutes. Verify the breakout's SD pull-up and mode selection; avoid UART logging on GPIO16. Native USB debugging is preferable. Check transistor pinout. This circuit is not a hardware power cutoff.

### Two different SD pins

The INMP441 **SD** pin sends microphone data to GPIO20. The MAX98357A **SD** pin controls shutdown and goes to the 2N3904 collector. Keep them separate. Only the two clock signals are shared. Connect LED cathodes to GND and each anode through its own resistor.

## Battery ADC

```
Switched OUT+ ---- 100k ----+---- 100k ---- OUT-
                            |
                            +---- GPIO0
                            |
                           100nF
                            |
                           OUT-
```

ADC voltage = battery voltage / 2. Use calibrated millivolt readings at 12 dB attenuation, compare against a multimeter and sample when audio is quiet. Start with 3.4 V low, 3.2 V critical, 3.0 V shutdown. These are voltage thresholds, not accurate state of charge. Test sag under load.

## Enclosure

Start around 120 x 70 x 35 mm, adjust to actual part dimensions. PETG, rounded edges, screws, secure insulated cell compartment, separate speaker chamber and mic gasket. Keep metal and battery away from antenna. Expose charging connector and charger LEDs; keep programming port internal. Verify temperatures and mechanical safety before use.
