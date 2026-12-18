# Test plan

[Project start guide](../README.md) · [Hardware](hardware.md) · [Firmware](../firmware/README.md) · [Server](../server/README.md)

Record actual results before proceeding to the next stage. Nothing is marked passed until verified.

## Stage A — USB bench, no battery

- [ ] Inspect actual module markings, polarity, fuse and wiring.
- [ ] Confirm ESP-IDF 5.4.x and esp32c6 target; run idf.py build.
- [ ] Flash with battery circuit disconnected; verify USB console and boot.
- [ ] Wire and test LEDs and independent buttons, including chord timing.
- [ ] Verify microphone waveform, speaker tone at low volume and mute.
- [ ] Confirm no microphone frames are sent outside an accepted call.

## Stage B — Server and network

- [ ] Build and start Docker Compose; verify local /health.
- [ ] Verify remote HTTPS /health and valid TLS chain.
- [ ] For Cloudflare Tunnel, verify the published route reaches the correct private origin and both phones authenticate over WSS without an interactive login.
- [ ] Leave both phones idle for several hours; verify an incoming call still rings, then test reconnection and call-state reset after restarting cloudflared.
- [ ] Verify authentication, invalid tokens, duplicate devices, malformed messages.
- [ ] Provision Wi-Fi using setup AP and manual 192.168.4.1 page.
- [ ] Test wrong password, cancellation, timeout, stored credentials and boot reset.
- [ ] Confirm setup AP is password protected and credential submission is AP-local.
- [ ] Test ring, accept, reject, cancel, busy, timeout and disconnect from both sides.
- [ ] Test simultaneous dial, Wi-Fi outages, server restart and reconnect.
- [ ] Test calls between two different home networks.
- [ ] Check audio latency, clipping and echo; voice switching is not full AEC.
- [ ] Verify no secrets in Git and no audio persistence.

## Stage C — Supervised battery integration

- [ ] Measure 3.3 V regulator separately with current-limited supply.
- [ ] Verify external 3V3 injection compatibility or isolate onboard regulator.
- [ ] Calibrate ADC with bench supply and meter; enable BATTERY_MONITOR_ENABLED.
- [ ] Test low-battery deep sleep at 3.0 V using bench supply, not by overdischarging a real cell.
- [ ] Measure remaining current in deep sleep; it is not electrical isolation.
- [ ] Verify TP4056 charge termination, temperature and protection with appropriate lab equipment, not deliberate cell shorts.
- [ ] Verify fuse DC rating and peak current margin.
- [ ] Check enclosure, strain relief, insulation, speaker volume and cell security.

Do not hand the prototype to children until independent protection, charging temperature monitoring, mechanical and electrical safety have been addressed. No separate hardware cutoff is part of the current prototype. Charge switched off.
