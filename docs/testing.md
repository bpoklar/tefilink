# Test plan

- [ ] Inspect actual module markings, polarity, fuse and wiring.
- [ ] With battery circuit disconnected, power ESP by USB and test GPIOs.
- [ ] Measure 3.3 V regulator separately with current-limited supply.
- [ ] Verify mic waveform and speaker tone at low volume; test mute.
- [ ] Verify local server authentication, invalid tokens, duplicate devices, malformed messages.
- [ ] Test ring, accept, reject, cancel, busy, timeout and disconnect from both sides.
- [ ] Test simultaneous dial, Wi-Fi outages, server restart and reconnect.
- [ ] Test first-boot portal, wrong password, cancellation and credential reset.
- [ ] Verify TLS certificate validation and no secrets in repository.
- [ ] Check audio latency, clipping and echo; voice switching is not full AEC.
- [ ] Calibrate ADC with bench supply and meter; test low-battery deep sleep at 3.0 V without discharging a real cell below its limit.
- [ ] Measure remaining current in deep sleep; it is not electrical isolation.
- [ ] Verify TP4056 charge termination, temperature and protection with appropriate lab equipment, not deliberate cell shorts.
- [ ] Verify fuse DC rating and peak current margin.
- [ ] Check enclosure, strain relief, insulation, speaker volume and cell security.

Do not hand the prototype to children until independent protection, charging temperature monitoring, mechanical and electrical safety have been addressed. No separate hardware cutoff is part of the current prototype.
