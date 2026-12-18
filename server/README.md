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

Edit .env with two different generated tokens (DEVICE_A_TOKEN and DEVICE_B_TOKEN). Keep them privately; the matching token goes in each phone's firmware configuration. The default Docker VM host port is **18765** (set `HOST_PORT` in `.env` to override it if already in use). Bun stays on port 8080 inside the container, so other containers can also use their own internal port 8080. Keep `BIND_IP=127.0.0.1` for a cloudflared connector or reverse proxy running directly on the same VM.

For an existing deployment, add `HOST_PORT=18765` to your existing `.env` (do not overwrite the device tokens), update the tunnel route or reverse proxy upstream, then recreate the container. A previously configured `PORT=8080` can be removed from `.env`; Compose sets the internal port.

```sh
chmod 600 .env
docker compose config --quiet
docker compose up -d --build
docker compose ps
curl -f http://127.0.0.1:18765/health
```

Expected response: ok. This verifies HTTP health only, not calls. View logs using docker compose logs -f (Ctrl+C exits logs without stopping service).

## 2. Configure secure access with Cloudflare Tunnel

TefiLink uses an ordinary HTTP WebSocket upgrade and then streams binary PCM audio and call-control messages over the established connection. Use a Cloudflare Tunnel **HTTP published application route**, not a raw TCP/UDP or SIP service. Both ESP32s use WSS on public port 443. No inbound port forwarding or separate public reverse proxy is required.

### Use an existing cloudflared connector

1. Deploy the Bun container and verify its local health check.
2. In [Cloudflare Zero Trust](https://one.dash.cloudflare.com/), open your existing tunnel (under Networks / Connectors) and add a published application route for a hostname such as `phone.example.com` on your Cloudflare-managed domain.
3. Choose service type **HTTP** and use the origin that matches where cloudflared runs:

| cloudflared location | Service URL | Requirements |
|---|---|---|
| Directly on the Docker VM | `http://127.0.0.1:18765` | Keep `BIND_IP=127.0.0.1` |
| Container on the same shared Docker network | `http://tefilink:8080` | Both containers must join that network |
| Separate VM / host | `http://DOCKER_VM_PRIVATE_IP:18765` | Set `BIND_IP` to the Docker VM private IP and restrict access to the connector |

Replace placeholders with your real domain and addresses. If the host port is customized, use that port instead of 18765. A connector in a normal Docker bridge network cannot reach the host's loopback address through its own `127.0.0.1`. The same-host service URL also applies to a connector using host networking.

### Shared Docker network (if cloudflared is a container)

Use the existing external network of your cloudflared deployment. For example, if that network is named `cloudflare`, add the following to a local Compose override for TefiLink (e.g. `docker-compose.tunnel.yml`):

```yaml
services:
  tefilink:
    networks:
      - default
      - cloudflare

networks:
  cloudflare:
    external: true
    name: cloudflare
```

Replace the network name as needed. Ensure the cloudflared service also joins the same network in its own persistent Compose configuration. From the server directory, run:

```sh
docker compose -f docker-compose.yml -f docker-compose.tunnel.yml up -d --build
```

In this arrangement, the tunnel uses TefiLink's container DNS name and internal port 8080. The loopback-only host port 18765 may remain available for local troubleshooting; it is not needed by the tunnel. Keep using both Compose files for subsequent operations while using this override.

### Cloudflare and device security

- Confirm WebSockets are enabled for the domain (Network settings). Cloudflare supports proxied WebSockets; the tunnel must be online and have outbound access to Cloudflare (TCP/UDP 7844 as required by the connector).
- Leave the public service on HTTPS/WSS. The HTTP origin is private; Cloudflare terminates public TLS, so it is a trusted intermediary and the audio is not end-to-end encrypted. Do not expose the HTTP origin directly to the internet.
- TefiLink already authenticates each device with its own bearer token. Do not put an interactive Cloudflare Access login or browser challenge in front of this endpoint without adapting the firmware; the ESP32 cannot complete those challenges. Cloudflare Access service-token authentication would require additional headers and configuration, and is not implemented in the current firmware. Keep the existing unique device tokens secret regardless.
- Never commit the tunnel token, real device tokens, or local configuration. Do not disable TLS certificate verification on the ESP32.
- Cloudflare can terminate idle or disrupted WebSockets. The server sends WebSocket pings and the firmware reconnects after disconnects; test incoming calls after long idle periods and after a tunnel restart. An interrupted call is ended, not resumed automatically.

Check from a separate network:

```sh
curl -f https://phone.example.com/health
```

Expected response: ok. This verifies the route, not WebSocket audio. Set both phones' `SERVER_URI` to `wss://phone.example.com/connect` in their respective firmware configurations. Neither ESP32 needs cloudflared or WARP.

References: [Cloudflare Tunnel setup](https://developers.cloudflare.com/tunnel/get-started/), [published application routes](https://developers.cloudflare.com/tunnel/concepts/routing/), [WebSockets](https://developers.cloudflare.com/network/websockets/), [Access service tokens](https://developers.cloudflare.com/cloudflare-one/access-controls/service-credentials/service-tokens/).

### Alternative: conventional reverse proxy

If you do not use Cloudflare Tunnel, expose HTTPS only through a trusted reverse proxy. For Caddy running directly on the same VM:

```caddyfile
phone.example.com {
    reverse_proxy 127.0.0.1:18765
}
```

For a proxy on another VM, bind TefiLink to its private IP and restrict the host port to the proxy using a network firewall or Docker-aware firewall rules. A container proxy on a shared Docker network can use `tefilink:8080`. Forward HTTPS 443 to the proxy, not the container. Use the actual host port and bind IP in your local health check.

For isolated LAN-only testing you can temporarily bind to a private address and use `ws://DOCKER_VM_IP:18765/connect` with disposable tokens, ALLOW_INSECURE_WS=1 in firmware. Never use that setting for real internet calls.

## 3. Configure the devices

Follow the [native ESP-IDF firmware guide](../firmware/README.md). Phone A uses DEVICE_ID A and DEVICE_A_TOKEN; phone B uses DEVICE_ID B and DEVICE_B_TOKEN. Both use the same WSS URI. ESP-IDF's public certificate bundle validates TLS; accurate time via SNTP is required.

## 4. Operations and troubleshooting

| Symptom | Check |
|---|---|
| Container exits | Two distinct 64-hex tokens, docker compose logs |
| Local health fails | Container state, port conflict, HOST_PORT, BIND_IP |
| Remote health fails | DNS, tunnel status, origin URL, firewall, TLS |
| Green double flashes | WSS path, device ID/token, TLS and NTP |
| Second board cannot connect | Distinct device IDs and tokens |
| Audio stalls | Wi-Fi quality, tunnel reconnects, proxy timeouts, firmware audio timing |

Update with git pull and docker compose up -d --build. Stop with docker compose down. Rotate exposed tokens in .env and reflash the affected device. Never commit secrets.

No database or audio recordings are created. Server state is in memory; restart terminates calls. The relay authenticates both peers but is not end-to-end encrypted. Trust the server operator.

## 5. Validation

Run the [test checklist](../docs/testing.md). No automated server test suite is included yet. A successful health response does not imply the relay or firmware is tested.
