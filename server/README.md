# Bun server on Proxmox Docker VM

Clone the project into your Linux Docker VM. Docker Engine and Compose v2 are required.

```sh
cd server
cp .env.example .env
openssl rand -hex 32
openssl rand -hex 32
# Edit .env and assign different generated tokens to A and B.
chmod 600 .env
docker compose up -d --build
docker compose logs -f
curl http://127.0.0.1:8080/health
```

Use a reverse proxy with a publicly trusted certificate and WebSocket upgrade support. If proxy runs on the VM, keep loopback binding. If it runs elsewhere, bind to a private VM address and firewall port 8080 to that proxy only. Forward HTTPS 443 to your proxy, not raw port 8080. For Caddy on the same VM:

```
phone.example.com {
    reverse_proxy 127.0.0.1:8080
}
```

Set your real DNS hostname, and firmware WSS URL and trusted root CA. Both homes need 2.4 GHz Wi-Fi and outbound HTTPS. No port forwards at clients. Keep tokens out of Git and logs; rotate if exposed. Health endpoint reveals no device data. No database or recordings. To update: git pull then docker compose up -d --build. To stop: docker compose down.

Local tests: bun install && bun test (requires Bun). Production container has no external runtime dependencies.
