import { createRelay } from "./relay.ts";

const port = Number(process.env.PORT ?? 8080);
if (!Number.isInteger(port) || port < 1 || port > 65535) {
  throw new Error("PORT must be a TCP port from 1 to 65535");
}

// The tunnel terminates public TLS. Compose controls the host bind address.
Bun.serve({
  hostname: "0.0.0.0",
  port,
  ...createRelay(process.env.DEVICE_A_TOKEN, process.env.DEVICE_B_TOKEN),
});
console.log(`TefiLink relay listening on port ${port}`);
