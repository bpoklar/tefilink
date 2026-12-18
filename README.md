# Tefi Phone (TefiLink)

**A private, self-hosted Wi-Fi telephone for kids.**

I wanted to give my kid a simple way to talk to his friend without giving him a smartphone. No social media, distractions, subscriptions or calls from strangers. Tefi Phone has two buttons, a microphone, a speaker and a server that I control.

> **Development prototype:** native ESP-IDF firmware and Bun server are not yet build- or hardware-validated. Adult-supervised bench development only. Do not give the battery-powered prototype to children until its electrical, charging, mechanical and audio safety are verified.

## Start here

Follow these steps in order. You do not need to assemble the battery circuit or print the case to start.

| Step | What to do | Guide | Done when |
|---|---|---|---|
| 1 | Gather parts and identify your board | [Hardware BOM and pinout](docs/hardware.md#bill-of-materials-per-phone) | Two sets of parts, correct regulator variant |
| 2 | Wire one USB-powered prototype | [Signal wiring](docs/hardware.md#signal-wiring) | Buttons, LEDs, mic and speaker connected |
| 3 | Deploy the Bun relay on a Docker VM | [Server deployment](server/README.md) | Health endpoint returns ok; two unique tokens generated |
| 4 | Install ESP-IDF, configure and flash phone A | [Firmware guide](firmware/README.md) | Firmware boots and setup LED flashes |
| 5 | Connect phone A to home Wi-Fi | [Wi-Fi setup](firmware/README.md#wi-fi-setup) | Green LED steady |
| 6 | Repeat for phone B using its own token | [Firmware guide](firmware/README.md) | Both phones online |
| 7 | Test calling, rejection, cancellation and reconnection | [Controls and protocol](docs/protocol.md), [Test checklist](docs/testing.md) | Calls work between two networks |
| 8 | Integrate the battery under supervision | [Power wiring and safety](docs/hardware.md#power-wiring) | Measured voltage, current and temperatures within limits |
| 9 | Design enclosure after measurements | [Enclosure guide](docs/hardware.md#enclosure) | Components secure and acoustically isolated |

## How it works

```mermaid
flowchart LR
 A[Phone A / ESP32-C6] <-->|WSS via home Wi-Fi| S[Bun relay / Docker / Proxmox]
 B[Phone B / ESP32-C6] <-->|WSS via home Wi-Fi| S
```

The server authenticates two fixed peers, controls call state and relays audio only after a call is accepted. No recordings or automatic answering. Both phones initiate outbound connections; no incoming ports are needed at either home. TLS protects transport to the trusted server, not end-to-end encryption. The recommended deployment uses [Cloudflare Tunnel](server/README.md#2-configure-secure-access-with-cloudflare-tunnel) so no inbound router ports are needed; Cloudflare terminates public TLS and is a trusted intermediary.

| Control | Function |
|---|---|
| Green button | Call / accept |
| Red button | Reject / cancel / hang up; battery check when idle |
| Hold both 5 s | Wi-Fi setup when idle |
| Hold red 8 s | Restart when idle |
| Hold both at boot 15 s | Clear Wi-Fi credentials |
| Green LED | Wi-Fi and server |
| Blue LED | Call |
| Red LED | Battery |

## Hardware overview

![Tefi Phone components laid out before assembly](images/hardware-components.webp)

*Parts gathered for the first prototype, before assembly.*

```mermaid
flowchart TD
 USB[5 V USB-C] --> CH[TP4056 with DW01A and 8205A]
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

See the [hardware guide](docs/hardware.md) for all wiring diagrams, GPIO assignments, transistor mute circuit, voltage divider, capacitors and BOM.

## Repository map

- [firmware/](firmware/) — native ESP-IDF 5.4.x C++ project, FreeRTOS, I2S, ADC, Wi-Fi, HTTP provisioning and WebSocket client. No Arduino or PlatformIO.
- [server/](server/) — Bun TypeScript call relay, Dockerfile and Compose.
- [docs/hardware.md](docs/hardware.md) — BOM and schematics.
- [docs/protocol.md](docs/protocol.md) — controls, LED states and wire protocol.
- [docs/testing.md](docs/testing.md) — validation checklist.
- [images/](images/) — project photos and build progress.

## Current limitations

Voice switching is experimental, not full acoustic echo cancellation. The firmware and server need compilation and integration testing. No standalone hardware undervoltage cutoff is included per the chosen design. TP4056 protection can disconnect below the Samsung cell's specified minimum voltage; firmware shutdown is not electrical isolation. Charge switched off; the module has no proper power path or verified cell temperature monitoring. Validate external 3.3 V injection before using the battery. See [battery safety](docs/hardware.md#power-wiring).

Never commit real device tokens, Wi-Fi credentials, private server addresses or local configuration. OTA, dashboard and recorded voice prompts are future features.
