#pragma once
#define DEVICE_ID "A"
#define DEVICE_TOKEN "replace-with-64-hex-token"
#define SERVER_HOST "phone.example.com"
#define SERVER_PORT 443
#define SERVER_PATH "/connect"
#define USE_TLS 1
#define SETUP_PASSWORD "replace-with-unique-password"
// Paste the trusted root CA PEM for your reverse proxy certificate.
static const char ROOT_CA[] = R"PEM(
-----BEGIN CERTIFICATE-----
REPLACE_ME
-----END CERTIFICATE-----
)PEM";
