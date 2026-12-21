# Firmware — native ESP-IDF

[Project guide](../README.md) · [Pin diagram](../images/tefi-pin-wiring.svg) · [Server setup](../server/README.md)

Target: ESP32-C6 Super Mini (HESTORE 10051718), 4 MB flash. Framework: **ESP-IDF 5.4.x**, native C++ and FreeRTOS. No Arduino or PlatformIO. Portable tests cover selected logic. A target build and hardware validation are still required.

## 1. Install tools

Use [Espressif's ESP-IDF installation guide](https://docs.espressif.com/projects/esp-idf/en/v5.4/esp32c6/get-started/index.html) and select the 5.4 release series. Windows: install ESP-IDF Tools or VS Code ESP-IDF extension, open its ESP-IDF terminal. Linux/macOS: source export.sh from your IDF installation. Verify:

```sh
idf.py --version
```

## 2. Wire a USB-only prototype

Follow [hardware signal wiring](../docs/hardware.md#signal-wiring). Disconnect the battery, regulator and charger from the ESP32 before attaching USB. For a bench test, power the mic from the board's 3.3 V rail and the amplifier from a separate current-limited bench supply within the amplifier module rating with common ground; do not connect 5 V to the mic or ESP GPIO. Start with low volume. Keep the external ESP 3V3 feed disconnected while attaching USB. Never ground a speaker output.

## 3. Configure each phone

Deploy the [Bun server](../server/README.md) first and generate two tokens. From repository root:

```sh
cd firmware
test -e main/config.h || cp main/config.example.h main/config.h
```

On PowerShell use `if (!(Test-Path main/config.h)) { Copy-Item main/config.example.h main/config.h }`. Edit `main/config.h` locally. Keep the quotes around string values.

- DEVICE_ID: A on first phone, B on second.
- DEVICE_TOKEN: matching 64-character hexadecimal token from server .env.
- SERVER_URI: use your actual public `wss://YOUR_HOSTNAME/connect` on both phones. Replace the example hostname. Port 18765 belongs only to the private VM connection.
- SETUP_PASSWORD: unique 8–63 byte Wi-Fi setup password for each phone. This is separate from the household Wi-Fi password.
- BATTERY_MONITOR_ENABLED: leave 0 on USB bench; set 1 only after wiring/calibrating the ADC.
- ALLOW_INSECURE_WS: leave 0. For isolated local bench only use 1 and ws:// with disposable tokens.

The firmware contains the device token and setup password. Do not share built binaries. The IDF certificate bundle verifies public TLS roots. SNTP must work before WSS. Never disable certificate validation for internet use. config.h is ignored by Git. The example is enough for compile-only testing, but the firmware refuses placeholder credentials at runtime.

## 4. Build and flash

Run these commands from `firmware/` in an ESP-IDF terminal. Set the target once for a fresh checkout. Repeating `set-target` resets the project configuration.

```sh
idf.py set-target esp32c6
idf.py build
idf.py -p COM5 flash monitor
```

Replace COM5 with your actual Windows COM port or /dev/ttyACM0 on Linux. Native USB Serial/JTAG console avoids GPIO16 UART conflicts. If flashing fails, hold BOOT, press and release RST, release BOOT and retry. Exit monitor with Ctrl+].

For phone B, unplug A, change `DEVICE_ID`, `DEVICE_TOKEN` and `SETUP_PASSWORD` in `main/config.h`, and repeat the build and flash steps using B's serial port. A steady red LED at boot means the configuration is invalid. If you compiled the placeholder build before creating `config.h`, run `idf.py fullclean` once before rebuilding so the new header is detected.

## Wi-Fi setup

On first boot the green LED flashes rapidly. Connect a parent phone to Tefi-Setup-A or Tefi-Setup-B with its setup password, then manually browse to http://192.168.4.1. Enter the network name (up to 32 bytes) and WPA2 or stronger personal password (8–63 bytes). A blank password selects an open network. This version uses an AP-local HTTP form, not automatic captive-portal DNS redirection. Only the setup AP can submit credentials. Setup closes after successful association/IP assignment, or after five minutes. If the setup network stays open, wait 20 seconds and retry. Previously saved credentials are retained on failed setup. Wi-Fi setup tests association and DHCP only. A successful save still requires working DNS, NTP and access to the relay. Hold both buttons 5 seconds while idle to reopen setup; red exits. Hold both at boot for 15 seconds to erase Wi-Fi credentials.

Steady green means authenticated server ready. If green double flashes, check server reachability, DNS, NTP, TLS and token. If slow flashing, check 2.4 GHz Wi-Fi.

## 5. Validate calls and battery

Follow [controls and protocol](../docs/protocol.md) and [testing checklist](../docs/testing.md). Current voice switching is experimental, not full AEC. Audio buffers and timing need on-device validation. Battery monitoring is explicitly disabled by default; enabling it requires a connected calibrated divider. Deep sleep at low voltage is NOT a physical cutoff; switch off promptly. Charge switched off.

## Source layout

| File | Responsibility |
|---|---|
| main/main.cpp | Call state, LEDs, battery ADC, orchestration |
| main/network.cpp | Wi-Fi, NVS, HTTP setup, TLS WebSocket |
| main/audio.cpp | I2S capture/playback and voice switching |
| main/controls.cpp and controls.h | Button debounce and gestures |
| main/form.h and frames.h | Wi-Fi form decoding, WebSocket assembly and audio guard |
| main/idf_component.yml | Managed ESP WebSocket component |
| sdkconfig.defaults | ESP32-C6, flash, native USB and TLS defaults |

References: [I2S](https://docs.espressif.com/projects/esp-idf/en/v5.4/esp32c6/api-reference/peripherals/i2s.html), [WebSocket component](https://components.espressif.com/components/espressif/esp_websocket_client/versions/1.4.0), [ADC calibration](https://docs.espressif.com/projects/esp-idf/en/v5.4.3/esp32c6/api-reference/peripherals/adc_calibration.html).
