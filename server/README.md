# TefiLink relay on Proxmox

[Project guide](../README.md) · [Firmware setup](../firmware/README.md) · [Tests](../docs/testing.md)

This guide uses two VMs. The **Docker VM** hosts Bun. The **connector VM** already runs cloudflared. No additional proxy or tunnel container is needed.

| Example value | Replace with |
|---|---|
| `192.168.1.50` | Docker VM's stable private IPv4 address |
| `192.168.1.20` | cloudflared VM's private IPv4 address, used as the firewall source |
| `phone.example.com` | Your public hostname on Cloudflare |
| `18765` | TCP port published on the Docker VM, configurable via `HOST_PORT` |

## 1. Start the relay

On the Docker VM, install Docker Engine with Compose v2, Git, curl and OpenSSL. Clone once and enter the server directory.

```sh
git clone https://github.com/bpoklar/tefilink.git
cd tefilink/server
docker compose version
```

If you already cloned the project, enter its `server/` directory and keep your existing `.env` and tokens.

### First installation

Create the private file and generate two independent tokens. This command preserves an existing file.

```sh
umask 077
if [ ! -e .env ]; then
  cp .env.example .env
  openssl rand -hex 32
  openssl rand -hex 32
fi
chmod 600 .env
```

Edit `.env` locally. Paste the first output into `DEVICE_A_TOKEN` and the second into `DEVICE_B_TOKEN`. Save them securely for flashing the matching phones. Never post tokens or share the output of an unredacted `docker compose config`.

Set these two lines using the **Docker VM's own address**. The template defaults to loopback for local testing, which a separate VM cannot reach.

```dotenv
BIND_IP=192.168.1.50
HOST_PORT=18765
```

Before exposing this address, restrict inbound TCP 18765 to the connector VM (example `192.168.1.20`) in the Proxmox VM firewall or an equivalent Docker-aware firewall. Check the rule is active and blocks other clients. Do not forward this port on the internet router. Docker maps the host port to Bun's internal port 8080. Remove a legacy `PORT=8080` line from `.env` if present.

```sh
docker compose config --quiet
docker compose up -d --build
docker compose ps
docker compose port tefilink 8080
```

The last command should print the Docker VM address and published port. On the **cloudflared VM**, test the same address.

```sh
curl -fsS --max-time 5 http://192.168.1.50:18765/health
```

Expect `ok`. If it fails, check the bind address, port and VM firewall before changing the tunnel. A bind to one private IP does not also publish the port on localhost.

## 2. Configure Cloudflare Tunnel

1. Open the existing tunnel in the [Cloudflare dashboard](https://dash.cloudflare.com/). Add a published application route for your phone hostname.
2. Set the service type to **HTTP** and the destination to `192.168.1.50:18765` using your Docker VM IP. Leave the path empty so both `/health` and `/connect` reach Bun.
3. Confirm WebSockets are enabled for the domain. The ESP32 cannot complete browser challenges or interactive Access login. It sends its own bearer token and device ID. Cloudflare Access service-token headers are not implemented.
4. Test from outside the home network, substituting your hostname.

```sh
curl -fsS --max-time 10 https://phone.example.com/health
curl -sS -o /dev/null -w '%{http_code}\n' https://phone.example.com/connect
```

Expect `ok` then `401`. The second request intentionally omits credentials. A login redirect or HTML challenge will prevent the phones from connecting. These checks cover routing and authentication rejection. Test the actual WebSocket upgrade and audio with both phones.

Use `wss://phone.example.com/connect` on both phones. Keep `ALLOW_INSECURE_WS=0`. The public connection uses port 443. The connector opens the tunnel outbound, so neither home needs incoming router ports.

**Trust boundary.** Cloudflare terminates public TLS. The HTTP hop between VMs carries device credentials and audio in cleartext. Use a trusted isolated network. If that path is untrusted, configure a verified HTTPS origin before sending real credentials. This project has no end-to-end encryption. The relay keeps state in RAM and does not record calls.

### Other deployments

| Connector location | Origin |
|---|---|
| On the Docker host itself | `http://127.0.0.1:18765` with the default bind address |
| A container on a shared Docker network | `http://tefilink:8080` with both services attached to that network |

For the shared-network case, an optional local `docker-compose.tunnel.yml` can attach TefiLink to an existing network called `cloudflare`. Replace the network name as needed.

```yaml
services:
  tefilink:
    networks: [default, cloudflare]
networks:
  cloudflare:
    external: true
    name: cloudflare
```

Use `docker compose -f docker-compose.yml -f docker-compose.tunnel.yml up -d --build` and pass both files for subsequent operations. With a conventional reverse proxy instead of a tunnel, preserve WebSocket upgrades and authentication headers. For example, Caddy on the Docker host can use the loopback binding.

```caddyfile
phone.example.com {
    reverse_proxy 127.0.0.1:18765
}
```

## 3. Configure and test the phones

Follow the [ESP-IDF guide](../firmware/README.md) and [first-call checklist](../docs/testing.md#first-call). A server restart ends the current call. Test both a long idle period and a connector restart before relying on incoming calls.

## Operations

Run these commands in `server/`. Keep the same host port in the firewall, tunnel and local health check if you change `HOST_PORT`.

| Task | Command |
|---|---|
| See relay logs | `docker compose logs -f tefilink` |
| Apply a bind address, token or port change | `docker compose up -d` |
| Update the source and image | `git pull --ff-only && docker compose up -d --build` |
| Stop the relay | `docker compose down` |
| Run handler tests with Bun installed | `bun test` |

Rotate exposed device tokens in `.env`, recreate the container and reflash the affected phone. The cloudflared tunnel token belongs only on the connector VM.

| Symptom | First checks |
|---|---|
| Container exits | Two different 64-character hexadecimal tokens, valid bind IP, available port |
| HTTP 502 through Cloudflare | Run the private health check on the connector VM. Check origin IP, service type and firewall. |
| Green double flashes | Check DNS, clock sync, TLS, WSS path, device ID/token and browser challenges |
| Only one device connects | Ensure the boards have different IDs and matching tokens. Only one socket per ID is allowed. |
| Calls drop | Review Wi-Fi, tunnel restarts, relay logs and firmware audio timing |

References · [Cloudflare routing](https://developers.cloudflare.com/tunnel/concepts/routing/) · [WebSockets](https://developers.cloudflare.com/network/websockets/) · [Docker published ports](https://docs.docker.com/engine/network/port-publishing/) · [Docker firewall rules](https://docs.docker.com/engine/network/firewall-iptables/)
