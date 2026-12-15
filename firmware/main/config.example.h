#pragma once
// Copy to config.h (ignored by Git). Each phone must use a distinct ID/token.
#define DEVICE_ID "A"
#define DEVICE_TOKEN "replace-with-64-hex-token"
#define SERVER_URI "wss://phone.example.com/connect"
#define SETUP_PASSWORD "replace-with-unique-password"
// Enable only after wiring and calibrating the battery divider.
#define BATTERY_MONITOR_ENABLED 0
// Local isolated bench only; never use real production tokens over ws://.
#define ALLOW_INSECURE_WS 0
