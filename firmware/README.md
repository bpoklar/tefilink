# ESP32-C6 firmware

This is an experimental Arduino-ESP32 3.x implementation using the ESP-IDF standard I2S driver. The pioarduino platform is pinned to a proposed release; installation/build has not been verified. See hardware and testing guides.

1. Install VS Code and PlatformIO, or PlatformIO CLI.
2. Copy src/config.example.h to src/config.h (ignored by Git).
3. Set DEVICE_ID to A or B and its matching server token; set hostname, port, path, unique setup password and trusted root CA. Keep TLS enabled for internet usage. Set USE_TLS=0 only on an isolated bench LAN.
4. Disconnect external battery power before connecting USB. Build and upload:

```sh
cd firmware
pio run
pio run -t upload
pio device monitor
```

5. On first boot connect to Tefi-Setup-A or B with your setup password. Visit http://192.168.4.1. Enter 2.4 GHz network name and password. The portal uses a protected AP and expires after five minutes. Incorrect credentials are not saved.
6. On the other phone repeat with its own ID/token. Green indicates authenticated server readiness.
7. Test a call and adjust microphone gain and acoustic isolation. Current code uses simple voice switching, not acoustic echo cancellation. Volume cap is provisional, not a measured safe sound-pressure limit.

Battery ADC monitoring requires actual calibration. For USB-only bench testing an unconnected ADC is ignored; the power circuit must be validated independently. Deep sleep is NOT hardware isolation. Switch off while charging. OTA, Slovene voice prompts and a dashboard are future features, not included.
