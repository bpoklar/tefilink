# Tefi Phone (TefiLink)

A private, self-hosted Wi-Fi telephone for kids.

I wanted to give my kid a simple way to talk to his friend without giving him a smartphone. No social media, distractions, subscriptions or calls from strangers. Tefi Phone uses two buttons, a microphone and a speaker, with a server that I control.

> **Prototype:** firmware and server are initial reference implementations, not hardware-tested or certified for children's use. Adult-supervised development only until power, charging, audio volume and enclosure safety are validated.

## Architecture

```mermaid
flowchart LR
 A[Phone A / ESP32-C6] <-->|WSS over home Wi-Fi| S[Bun server / Docker / Proxmox]
 B[Phone B / ESP32-C6] <-->|WSS over home Wi-Fi| S
```

The server authenticates two fixed peers, manages ringing and relays audio only after acceptance. No audio recording or automatic answering. Both phones initiate outbound connections; no inbound ports at either house.

## Hardware

See [complete wiring and BOM](docs/hardware.md), [controls and protocol](docs/protocol.md), and [testing checklist](docs/testing.md).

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

## Getting started

1. Build the USB-powered audio prototype first, with the battery disconnected.
2. Follow the hardware guide and verify voltage and pin assignments.
3. Deploy the server on the Docker VM, following [server setup](server/README.md).
4. Configure and flash each device using [firmware instructions](firmware/README.md).
5. Hold both buttons to configure home Wi-Fi, then test calls on different networks.
6. Complete the supervised test checklist before integrating the battery.

## Photos

Project photos and enclosure files will be added later.

## Status

Initial V1 development. Full-duplex acoustic echo cancellation is not implemented; initial firmware uses voice switching. No separate hardware undervoltage cutoff is included per the chosen design; the firmware warning/shutdown is not a substitute for one. The TP4056's protection threshold can be below the Samsung cell's specified minimum voltage. Do not treat this battery design as ready for unsupervised child use. Charge switched off; the module has no proper power path or verified cell temperature monitoring.

No secrets, Wi-Fi passwords, real device tokens or private server addresses belong in this public repository.
