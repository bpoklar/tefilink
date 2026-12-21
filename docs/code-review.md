# Code review and validation status

[Project guide](../README.md) · [Run the tests](testing.md)

## What changed

- **Call handling.** The relay keeps one call per pair. An incoming phone now needs a fresh press of green and a matching server acknowledgement before it can transmit. Holding green before ringing starts cannot answer on release. A stalled request, acceptance or hangup reconnects the socket after five seconds instead of restarting the whole phone.
- **Audio.** The ESP32 discards the first five complete microphone blocks after acceptance (about 100 ms at 20 ms per block). This covers the four configured DMA descriptors and one in-flight block. It also clears transmitted DMA buffers after use. This trades the first fraction of speech for a guard against stale data. Verify actual behavior with the microphone on a board.
- **Connectivity.** Clean WebSocket closure, transport failure, oversized messages and loss of queued control data reset the session. Continuation frames and ESP callback chunks are assembled separately with a 2048-byte limit. Late events from an obsolete socket cannot replace an active relay session.
- **Wi-Fi.** The form and credential submission both check the setup interface. Invalid form escapes are rejected. A password-protected network requires WPA2 or stronger. The saved station configuration is replaced after association and an IP address are confirmed.
- **Deployment.** The main guide follows the two-VM layout and checks the origin from the connector VM. The Docker build context excludes local settings and tests.

## Evidence and limits

| Area | Verification |
|---|---|
| Relay handlers | Local tests under Node 24 using simulated sockets. Includes device authentication, rejection, cancellation, simultaneous dial, reconnect, backpressure and audio gating. |
| Portable C++ | Host tests with GCC and undefined-behavior checks for buttons, form decoding, frame assembly and the capture guard. |
| Bun and Docker | Still need a Bun run, Compose deployment and live WebSocket upgrade. |
| ESP32-C6 | Still needs an ESP-IDF 5.4.x build, flashing and hardware tests. No timing, acoustic, RF or battery measurements are implied. |

## Remaining risks

1. Audio and networking share a task. Measure overruns, latency and echo. Voice switching can suppress speech when both people talk. Digital attenuation alone cannot establish safe sound pressure.
2. The connector-to-relay HTTP hop carries plaintext. The relay and TLS terminator are trusted. Device secrets are compiled into firmware and Wi-Fi credentials are stored in NVS. A Wi-Fi reset does not revoke a device token.
3. The battery monitor defaults off. Even when enabled, low-voltage sleep leaves external loads connected. Check [power limitations](hardware.md#power-wiring) before any battery work.
