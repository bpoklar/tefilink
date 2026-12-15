# Server deployment — Bun on a Proxmox Docker VM

[Back to project guide](../README.md) · [Firmware setup](../firmware/README.md)

## 1. Prepare your VM

Use your existing Linux Docker VM with Docker Engine, Compose v2, Git and OpenSSL. Run:

```sh
docker --version
docker compose version
git clone https://github.com/bpoklar/tefilink.git
cd tefilink/server
cp .env.example .env
openssl rand -hex 32
openssl rand -hex 32
```

Edit .env with two different generated tokens (DEVICE_A_TOKEN and DEVICE_B_TOKEN). Keep them privately; the matching token goes in each phone's firmware configuration. Keep PORT at 8080 for the supplied Compose file.

```sh
chmod 600 .env
docker compose config --quiet
docker compose up -d --build
docker compose ps
curl -f http://127.0.0.1:8080/health
```

Expected response: ok. This verifies HTTP health only, not calls. View logs using docker compose logs -f (Ctrl+C exits logs without stopping service).

## 2. Configure secure access

Use a DNS hostname pointing at your public reverse proxy and a publicly trusted TLS certificate. Both devices connect to wss://YOUR_HOST/connect. Do not expose port 8080 directly to the internet.

For Caddy on the same VM:

```caddyfile
phone.example.com {
    reverse_proxy 127.0.0.1:8080
}
```

Replace the example hostname. If using your existing reverse proxy on another VM, set BIND_IP in .env to the Docker VM's private address, recreate the container and firewall TCP 8080 so only the proxy can reach it. Proxy must forward WebSocket upgrades and authentication headers; allow long-lived connections. Forward HTTPS 443 to the proxy, not the container. Neither child's home needs port forwarding.

Check from a separate network:

```sh
curl -f https://phone.example.com/health
```

For isolated LAN-only testing you can temporarily bind to a private address and use ws:// with disposable tokens, ALLOW_INSECURE_WS=1 in firmware. Never use that setting for real internet calls.

## 3. Configure the devices

Follow the [native ESP-IDF firmware guide](../firmware/README.md). Phone A uses DEVICE_ID A and DEVICE_A_TOKEN; phone B uses DEVICE_ID B and DEVICE_B_TOKEN. Both use the same WSS URI. ESP-IDF's public certificate bundle validates TLS; accurate time via SNTP is required.

## 4. Operations and troubleshooting

| Symptom | Check |
|---|---|
| Container exits | Two distinct 64-hex tokens, docker compose logs |
| Local health fails | Container state, port conflict, BIND_IP |
| Remote health fails | DNS, firewall, TLS, reverse proxy |
| Green double flashes | WSS path, device ID/token, TLS and NTP |
| Second board cannot connect | Distinct device IDs and tokens |
| Audio stalls | Wi-Fi quality, proxy timeouts, firmware audio timing |

Update with git pull and docker compose up -d --build. Stop with docker compose down. Rotate exposed tokens in .env and reflash the affected device. Never commit secrets.

No database or audio recordings are created. Server state is in memory; restart terminates calls. The relay authenticates both peers but is not end-to-end encrypted. Trust the server operator.

## 5. Validation

Run the [test checklist](../docs/testing.md). No automated server test suite is included yet. A successful health response does not imply the relay or firmware is tested.
