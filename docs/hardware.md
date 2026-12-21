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
| 100 kΩ | 4 | Two for the [divider](#battery-adc), one for mic data if needed, one for transistor bias |
| 10k ohm | 1 | Mute transistor base |
| 2N3904 | 1 | Amplifier mute |
| 100 nF ceramic (104) | 4 | One each at mic, ESP, amp and divider |
| 100 uF / 16 V | 1 | ESP supply |
| 470 uF / 16 V | 1 | Amplifier supply |
| Battery fuse | 1 | 2 A preliminary, validate rating |
| PCB, wires, PETG enclosure | as needed | Already available |

## Physical pin-level wiring diagram

![Pin-level wiring diagram matching the modules photographed for the first prototype](../images/tefi-pin-wiring.svg)

[Open the full-size wiring diagram](../images/tefi-pin-wiring.svg).

The ESP32 drawing is a component-side view with the USB-C connector at the right. The top header reads `7 6 5 4 3 2 1 0 RX TX`; the bottom reads `8 9 14 15 18 19 20 3V3 GND 5V`. TX is used as GPIO16 (mute), not UART. The other on-board pads are not used in this design.

The full pin diagram shows the charger by function. For actual solder pad positions, use the [USB-C-down close-up](#identify-the-charger-pads). The TPS63020 breakout has separate `VIN`/`GND` and `OUT`/`GND` pad pairs. Use the printed labels rather than physical position if the board is rotated or differs. It has voltage-selection markings; do not assume the selected output is 3.3 V. Verify the setting and measure the output before connecting the ESP or microphone.

The diagram is a proposed connection plan matched to the photographs and current firmware; it has not been electrically validated. For initial bench tests use ESP USB power, power the mic from the ESP 3V3 output, and use an appropriate separate current-limited amplifier supply with a common ground. Disconnect the external 3V3 regulator and leave the cell circuit isolated while programming over USB.

## Power wiring

> **Bench prototype for adult supervision.** Remove the cell and unplug both USB cables before soldering or checking continuity. Use a current-limited bench supply for tests. Keep loose cells away from children. Read the [CPSC warning about loose 18650 cells](https://www.cpsc.gov/Newsroom/News-Releases/2021/CPSC-Issues-Consumer-Safety-Warning-Serious-Injury-or-Death-Can-Occur-if-Lithium-Ion-Battery-Cells-Are-Separated-from-Battery-Packs-and-Used-to-Power-Devices).

![TP4056 with USB-C down, rocker switch, three power branches and GPIO0 voltage divider](../images/power-switch-divider.svg)

[Open the full-size switch and divider diagram](../images/power-switch-divider.svg) · [Build the divider](#battery-adc) · [Test before connecting GPIO0](#test-the-divider)

### Identify the charger pads

Hold the TP4056 **component side up, USB-C at the bottom** as in the close-up. The four top pads read left to right as follows. Check the printed labels on your own board.

| Top pad | Label | Wire |
|---|---|---|
| 1 · far left | OUT+ | Red wire to rocker switch S1 |
| 2 · inner left | B+ | Red holder lead through the fuse close to the holder |
| 3 · inner right | B− | Black holder lead only |
| 4 · far right | OUT− | Common ground for the electronics |

Leave the two lower pads beside USB-C empty when charging through USB-C. They are the alternative charging input. **Never connect B− to OUT− externally.** Doing so can bypass the board's protection. The B pads on the ESP32 board stay unused.

### Wire the rocker switch

S1 switches power to the entire phone. The holder stays connected to the charger so the cell can charge while the phone is off.

1. **Identify the contacts.** The diagram assumes a plain two-terminal ON/OFF rocker. With the switch disconnected, a continuity tester should beep in position I and stay silent in position O. Either lug can be terminal 1. If yours has more terminals or a lamp, verify its pinout first. Check the DC rating against peak load current.
2. **Wire the input.** Connect charger OUT+ to S1 terminal 1. Keep the holder wires on B+ and B− so switching off also leaves charging available.
3. **Make one junction.** Run one wire from S1 terminal 2 to an insulated junction on your prototype PCB. The diagram calls this point `VBAT_SW`. It is the point where you join the wires. On a board with isolated copper pads, join the intended pads with short soldered links.
4. **Branch out from that junction.** Connect it to TPS63020 **VIN**, MAX98357A **VIN** and one end of divider resistor **R1**. The amplifier uses switched cell voltage. The divider senses that same voltage and stops drawing from the cell when the rocker is off.
5. **Connect the returns.** Run TPS63020 GND, MAX98357A GND, ESP32 GND, microphone GND and the divider ground back to OUT−. Keep the speaker terminals separate from ground.
6. **Check the regulator separately.** Set and measure **3.30 V** at TPS63020 OUT relative to GND before connecting the microphone VDD or ESP32 3V3. Verify that your exact Super Mini allows external 3V3 power without backfeeding its regulator, or isolate that regulator first. Never apply cell voltage to 3V3, 5V or a GPIO. Disconnect external power and isolate the external 3V3 feed before programming over USB.

**Charging and limits.** Put S1 in O before charging through the TP4056. This board lacks dedicated power sharing, so a running phone can interfere with charge termination. S1 does not disconnect the holder from the charger or turn off an ESP powered through its own USB. Never leave charging unattended or charge a damaged cell. Verify charge current, termination voltage, temperature, fuse rating and protection thresholds before battery use.

This prototype has no separate undervoltage cutoff. The protection board may disconnect below the cell's specified discharge limit. Even with monitoring enabled, deep sleep leaves the regulator, amplifier and divider connected. Switch off and recharge promptly. A fuse cannot protect against low voltage or excessive charging temperature. For child use, first address [the outstanding safety checks](testing.md#stage-c--supervised-battery-integration).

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
| GPIO0 | [Tested divider midpoint](#test-the-divider) only |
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

### Why use a divider?

The ESP32-C6 uses its analog-to-digital converter (ADC) on **GPIO0** to estimate battery voltage. A full single cell can reach 4.20 V, too high for direct connection. Two equal resistors split that voltage in half. The firmware doubles the measured value to estimate the supply voltage. Measuring the regulated 3.3 V output would hide changes in the battery.

### Parts from the kit

No separate divider board is needed. Count these parts **within** the totals in the bill of materials. R1, R2 and C1 are labels for the three loose parts from your kit. Leave all parts already soldered to the charger alone.

| Part | Per phone | For two phones | How to identify it |
|---|---:|---:|---|
| R1 and R2 | 2 | 4 | 100 kΩ each. Check each loose resistor with a meter before soldering. |
| C1 | 1 | 2 | 100 nF = 0.1 µF ceramic, marked **104**. Either way round is fine. |

### Solder three connections

Use [panel 3 of the diagram](../images/power-switch-divider.svg). Make three electrically separate points on the PCB. The **midpoint** is simply where the two resistors meet.

| Point | Leads that must connect together |
|---|---|
| Switched positive | Wire from S1 terminal 2 (`VBAT_SW`) and the first end of R1 |
| Midpoint | Other end of R1, first end of R2, one leg of C1 and, **after testing**, a short wire to GPIO0 |
| Ground | Other end of R2, other leg of C1 and a wire to OUT− |

C1 sits in parallel with R2. Place it close to GPIO0 to reduce noise from Wi-Fi and the amplifier. Keep the sense wire away from the speaker leads. On the Super Mini with USB-C facing right, GPIO0 is the top pad marked **0**, between **1** and **RX**.

### Test the divider

1. Keep the cell, charger board, USB cables, regulator, amplifier and ESP disconnected from this test circuit. Test only S1, R1, R2 and C1. Leave the GPIO0 wire loose and insulated.
2. With the bench supply off, connect its positive lead to S1 terminal 1 **in place of** charger OUT+ and its negative lead to the divider ground **in place of** OUT−. Set 3.80 V with a low current limit. Never connect a bench supply across an installed cell.
3. Turn on the supply and set S1 to I. Set the meter to DC volts. Keep the black probe on divider ground. Touch the red probe first to S1 terminal 2 and then to the midpoint. The second reading should be close to half the first.

| S1 terminal 2 | Expected midpoint |
|---:|---:|
| 4.20 V | 2.10 V |
| 3.80 V | 1.90 V |
| 3.40 V | 1.70 V |
| 3.00 V | 1.50 V |

4. Set S1 to O. The midpoint should drop close to zero as C1 discharges. If the midpoint stays high, reads zero with S1 on or follows the full input, stop. Check the switch contacts, both resistor values, solder bridges and R2's ground connection.
5. Switch off and disconnect the supply. Connect the verified midpoint to GPIO0 with all power removed. Follow [firmware activation](../firmware/README.md#enable-battery-monitoring) and the [bench checklist](testing.md#stage-c--supervised-battery-integration) before using a cell.

For USB-only testing you can leave GPIO0 disconnected and keep `BATTERY_MONITOR_ENABLED` at `0`. That disables battery flashes, low-voltage warnings and low-voltage sleep. An unlit red LED alone says nothing about the battery.

Espressif documents the [GPIO0 / ADC1 channel 0 mapping](https://docs.espressif.com/projects/esp-idf/en/v5.4.3/esp32c6/api-reference/peripherals/gpio.html) and [ADC calibration and noise filtering](https://docs.espressif.com/projects/esp-idf/en/v5.4.3/esp32c6/api-reference/peripherals/adc_calibration.html).

## Enclosure

Start around 120 x 70 x 35 mm, adjust to actual part dimensions. PETG, rounded edges, screws, secure insulated cell compartment, separate speaker chamber and mic gasket. Keep metal and battery away from antenna. Expose charging connector and charger LEDs; keep programming port internal. Verify temperatures and mechanical safety before use.
