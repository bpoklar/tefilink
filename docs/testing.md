# Test plan

[Project start guide](../README.md) · [Hardware](hardware.md) · [Firmware](../firmware/README.md) · [Server](../server/README.md)

Record actual results before proceeding to the next stage. Nothing is marked passed until verified.

## Run local tests

From the repository root, use a C++17 compiler and Bun. These tests use dummy credentials and simulated relay sockets. They need no production configuration.

```sh
(cd server && bun test)
for test in firmware/test/*_test.cpp; do
  c++ -std=c++17 -Wall -Wextra -Werror -pedantic -Ifirmware/main "$test" -o /tmp/tefi-test || exit 1
  /tmp/tefi-test || exit 1
done
```

With Node 24 you can also run `node --test server/test/relay.test.mjs`. The two C++ programs exit silently on success. Run an ESP-IDF build separately. See the [review](code-review.md) for what has been verified.

## First call

1. With both phones steady green, press green on A. A should blink blue slowly and B should ring and blink blue rapidly.
2. Reject on B. Both should stop ringing. Repeat and cancel on A. Repeat once more and leave the phones unanswered for 30 seconds.
3. Call again and accept with a fresh green press on B. Both blue LEDs should become steady. Speak in turns. Press red on either phone and confirm both return to idle.
4. Reverse A and B. Power off one device and check the other gives an unavailable tone on the next attempt after the relay detects the disconnect.
5. On a private test bench, use a distinctive tone before acceptance and silence afterwards. Check that the remote speaker never plays pre-call sound, including on an immediate redial. Verify that holding green before an incoming call and releasing it afterward cannot accept it.
6. Interrupt the connection during a test call. Verify both phones leave the call, reconnect and require a new explicit answer. Avoid restarting a shared tunnel while other services depend on it.

## Stage A — USB bench, no battery

- [ ] Inspect actual module markings, polarity, fuse and wiring.
- [ ] Confirm ESP-IDF 5.4.x and esp32c6 target; run idf.py build.
- [ ] Flash with battery circuit disconnected; verify USB console and boot.
- [ ] Wire and test LEDs and independent buttons, including chord timing.
- [ ] Verify microphone waveform, speaker tone at low volume and mute.
- [ ] Confirm no microphone frames are sent outside an accepted call.

## Stage B — Server and network

- [ ] Build and start Docker Compose. Check /health from the connector VM using the Docker VM private IP and configured port.
- [ ] Verify remote HTTPS /health and valid TLS chain.
- [ ] For Cloudflare Tunnel, verify the published route reaches the correct private origin and both phones authenticate over WSS without an interactive login.
- [ ] Leave both phones idle for several hours; verify an incoming call still rings, then test reconnection and call-state reset after restarting cloudflared.
- [ ] Verify authentication, invalid tokens, duplicate devices, malformed messages.
- [ ] Provision Wi-Fi using setup AP and manual 192.168.4.1 page.
- [ ] Test wrong password, cancellation, timeout, stored credentials and boot reset.
- [ ] Confirm setup AP is password protected and credential submission is AP-local.
- [ ] Test simultaneous dialing, acceptance, rejection, cancellation, timeout and disconnect from both sides.
- [ ] Test Wi-Fi outages, server restart and reconnect.
- [ ] Test calls between two different home networks.
- [ ] Check audio latency, clipping and echo; voice switching is not full AEC.
- [ ] Verify no secrets in Git and no audio persistence.

## Stage C — Supervised battery integration

Keep the cell and charger disconnected for all simulated voltage checks. Use a current-limited supply in place of the charger output.

- [ ] Verify [switch continuity and wiring](hardware.md#wire-the-rocker-switch) with all power removed. Check for unintended bridges between B− and OUT−.
- [ ] With GPIO0 disconnected, [test the divider](hardware.md#test-the-divider). Check 3.80 V in gives about 1.90 V at the midpoint and switching off brings it near zero.
- [ ] Measure 3.3 V regulator separately with current-limited supply.
- [ ] Verify external 3V3 injection compatibility or isolate onboard regulator.
- [ ] Power down before connecting GPIO0. [Enable monitoring and reflash](../firmware/README.md#enable-battery-monitoring) with external power isolated. Unplug USB before powering the phone from the bench supply.
- [ ] Check both VIN pins lose power with S1 off. With S1 on, use a meter at the switched junction and allow time for filtering. At 3.80 V, tap red while idle and expect three flashes. Verify the [other voltage bands](protocol.md#battery-indicators).
- [ ] Using only the bench supply, check for a brief pulse every five seconds near 3.35 V, rapid flashes near 3.15 V and deep sleep after five filtered readings at or below 3.00 V. Check supply stability and current draw to distinguish sleep from a brownout. Never drain a real cell for this test.
- [ ] Measure remaining current in deep sleep; it is not electrical isolation.
- [ ] Verify TP4056 charge termination, temperature and protection with appropriate lab equipment, not deliberate cell shorts.
- [ ] Verify fuse DC rating and peak current margin.
- [ ] Check enclosure, strain relief, insulation, speaker volume and cell security.

Do not hand the prototype to children until independent protection, charging temperature monitoring, mechanical and electrical safety have been addressed. No separate hardware cutoff is part of the current prototype. Charge switched off.
