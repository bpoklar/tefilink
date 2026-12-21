# Tefi Phone · TefiLink

A pair of two-button Wi-Fi phones built with ESP32-C6 boards, ESP-IDF and a self-hosted Bun voice relay.

I wanted my kid to be able to call his friend without giving either of them a smartphone. Green calls or answers. Red declines or hangs up. Each phone can reach only the other phone in the pair, and both families can use their own Wi-Fi.

![Tefi Phone components before assembly](images/hardware-components.webp)

> **Bench prototype.** Start with USB power and keep the battery circuit disconnected. The hardware, sound level, firmware build and two-phone audio path still need validation. Keep this prototype under adult supervision. See [review and limitations](docs/code-review.md).

## Start here

You can test the relay before soldering anything. Use the same wiring for both phones.

| Step | Guide | What to check |
|---|---|---|
| 1 | [Identify the components](docs/hardware.md#bill-of-materials-per-phone) and [open the pin diagram](images/tefi-pin-wiring.svg) | Orient the ESP32 component side up, USB-C to the right. |
| 2 | [Deploy Bun on the Docker VM](server/README.md#1-start-the-relay) | Generate two device tokens. Check the relay from the cloudflared VM on TCP 18765. |
| 3 | [Connect Cloudflare Tunnel](server/README.md#2-configure-cloudflare-tunnel) | The public HTTPS health check returns `ok` and an unauthenticated connection gets HTTP 401. |
| 4 | [Wire one phone for the bench](docs/hardware.md#signal-wiring) | Check grounds, LEDs, buttons, microphone, amplifier and speaker. Leave the cell out. |
| 5 | [Build and flash phone A](firmware/README.md) and [join Wi-Fi](firmware/README.md#wi-fi-setup) | Steady green means this phone authenticated. |
| 6 | Repeat for phone B with its own ID, token and setup password | Both phones have steady green LEDs. |
| 7 | [Make the first call](docs/testing.md#first-call) | Test both directions, rejection, hangup and reconnect. |
| 8 | [Wire the rocker switch](docs/hardware.md#wire-the-rocker-switch) and [build the battery divider](docs/hardware.md#battery-adc) | Use two 100 kΩ resistors and one 100 nF ceramic capacitor from the kit. Check for half the switched voltage before connecting GPIO0. |
| 9 | [Enable monitoring](firmware/README.md#enable-battery-monitoring) and [check battery safety](docs/testing.md#stage-c--supervised-battery-integration) | Test with a current-limited supply before considering battery operation or [enclosure assembly](docs/hardware.md#enclosure). |

## How it works

```mermaid
flowchart LR
 A[Phone A] <-->|WSS 443| CF[Cloudflare]
 B[Phone B] <-->|WSS 443| CF
 CF <-->|Encrypted tunnel| T[cloudflared VM]
 T <-->|Private HTTP / WS 18765| S[Bun on Docker VM]
```

Both phones initiate outbound WebSocket connections. The relay authenticates two fixed device IDs, manages ringing and forwards audio only during an accepted call. It keeps call state in memory and does not record audio. There is no public directory or automatic answering.

**Privacy boundary.** Cloudflare terminates public TLS. The example uses plain HTTP between the two VMs, so use an isolated, trusted network and restrict the relay port to the connector. Cloudflare and the relay can access call audio. The project does not provide end-to-end encryption.

## Using the phone

| Control | Action |
|---|---|
| Green | Call the other phone or accept an incoming call |
| Red | Reject, cancel or hang up. When idle, show battery level if monitoring is enabled. |
| Both for 5 seconds while idle | Open Wi-Fi setup |
| Red for 8 seconds while idle | Restart |
| Both held through the first 15 seconds of boot | Forget saved Wi-Fi, then release both buttons |

Green shows connectivity, blue shows the call state and red shows battery or configuration warnings. See [LED patterns and call protocol](docs/protocol.md).

## Hardware overview

```mermaid
flowchart TD
 USB[5 V USB-C] --> CH[TP4056 protection board]
 BAT[Samsung 35E 18650] --> F[Battery fuse] --> CH
 CH --> SW[Power switch]
 SW --> REG[TPS63020 3.3 V]
 SW --> AMP[MAX98357A]
 REG --> MCU[ESP32-C6 Super Mini]
 REG --> MIC[INMP441]
 MCU --> AMP
 MIC --> MCU
 AMP --> SPK[4 ohm 3 W speaker]
 MCU --- BTN[Two buttons]
 MCU --> LED[Three LEDs]
 SW --> DIV[100k / 100k ADC divider] --> MCU
```

[Open the switch and divider diagram](images/power-switch-divider.svg) for the actual charger pad order and ground returns. The [hardware guide](docs/hardware.md) covers polarity, the mute transistor and capacitor placement. Monitoring defaults off. Even when enabled, low-voltage sleep leaves external loads connected. Switch off before charging.

## Development

- [Server](server/) includes the Bun relay, Docker Compose file and handler tests.
- [Firmware](firmware/) contains the ESP-IDF 5.4.x application and portable C++ tests.
- [Test plan](docs/testing.md) covers local checks, tunnel connectivity, privacy, audio and power.
- [Code review](docs/code-review.md) records the current test scope and remaining limitations.
- [Photos and schematics](images/) show the actual prototype parts.

Keep device tokens, local configuration, firmware binaries and tunnel credentials out of Git.
