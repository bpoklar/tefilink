# Source review

Reviewed Bun relay and native ESP-IDF firmware. This is a static review, not a successful build or hardware test.

## Changes
- Server: explain authentication, authoritative call state, backpressure and stale call IDs. Handle duplicate dial requests and cancel/reject racing acceptance.
- Firmware: stop audio locally immediately when ending a call, wait for acknowledgement, recover if it never arrives, and reject malformed authentication tokens.
- Network: require full control-message writes, ignore queued messages after disconnect, document task ownership and provisioning.
- Audio: document I2S format, bounded queue, volume cap and experimental voice switching; use 16-bit conversion without the previous extra gain.
- Controls: document debounce, chords and wrap-safe timing.
- Battery: request GPIO mute hold in deep sleep. This is not electrical isolation; validate hardware.

## Open issues / testing priorities
- Compile against ESP-IDF 5.4.x and the pinned WebSocket component; run Bun server and test Docker deployment.
- Audio timing currently shares the main loop with networking. Under load it may underrun, overrun or drop frames; a dedicated audio task with bounded TX/RX queues is a future improvement. Hardware DMA may retain a short amount of pre-call audio unless explicitly drained at state changes; verify microphone privacy before use.
- Voice switching is not full AEC. Validate acoustic feedback and actual maximum sound pressure.
- Validate Wi-Fi credential replacement, AP isolation, certificate verification and WebSocket fragmented-message handling on real devices.
- Battery mute hold, ADC calibration and remaining sleep current require measurement. No physical undervoltage cutoff is included.
- No automatic answering or audio recording is intended.

See [test checklist](testing.md).