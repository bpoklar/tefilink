import { timingSafeEqual } from "node:crypto";
import type { ServerWebSocket } from "bun";

type Id = "A" | "B";
type Device = { id: Id };
type Client = ServerWebSocket<Device>;
type Upgrade = { upgrade(req: Request, options: { data: Device }): boolean };
type Call = {
  id: string;
  from: Id;
  to: Id;
  active: boolean;
  timer: ReturnType<typeof setTimeout>;
};

const other = (id: Id): Id => id === "A" ? "B" : "A";
const AUDIO_BYTES = 640; // 20 ms at 16 kHz, mono signed 16-bit PCM.
const RING_MS = 30_000;

// Each instance owns one pair. Tests exercise these same handlers without a live port.
export function createRelay(a?: string, b?: string) {
  const valid = (t?: string): t is string => !!t && /^[a-f0-9]{64}$/i.test(t);
  if (!valid(a) || !valid(b) || a.toLowerCase() === b.toLowerCase()) {
    throw new Error("Set two distinct 64-hex-character device tokens");
  }
  const credentials = { A: Buffer.from("Bearer " + a), B: Buffer.from("Bearer " + b) };
  const peers = new Map<Id, Client>();
  let call: Call | undefined;

  function send(id: Id, data: object) {
    peers.get(id)?.send(JSON.stringify(data));
  }

  function presence() {
    for (const id of peers.keys()) {
      send(id, { type: "peer.status", online: peers.has(other(id)) });
    }
  }

  function end(reason: string) {
    if (!call) return;
    const old = call;
    call = undefined;
    clearTimeout(old.timer);
    for (const id of [old.from, old.to]) {
      send(id, { type: "call.ended", callId: old.id, reason });
    }
  }

  function dial(from: Id) {
    // When both phones dial, the first request wins. The second still needs to accept.
    if (call) {
      const type = call.active ? "call.connected" :
        call.from === from ? "call.outgoing" : "call.incoming";
      send(from, { type, callId: call.id });
      return;
    }
    const to = other(from);
    if (!peers.has(to)) {
      send(from, { type: "call.unavailable" });
      return;
    }
    const id = crypto.randomUUID();
    const timer = setTimeout(() => {
      if (call?.id === id && !call.active) end("timeout");
    }, RING_MS);
    call = { id, from, to, active: false, timer };
    send(from, { type: "call.outgoing", callId: id });
    send(to, { type: "call.incoming", callId: id });
  }

  function fetch(req: Request, server: Upgrade) {
    const path = new URL(req.url).pathname;
    if (path === "/health") {
      return new Response("ok", { headers: { "Cache-Control": "no-store" } });
    }
    if (path !== "/connect") return new Response("Not found", { status: 404 });
    const id = req.headers.get("X-Device-ID");
    const supplied = Buffer.from(req.headers.get("Authorization") ?? "");
    if ((id !== "A" && id !== "B") || supplied.length !== credentials[id].length ||
        !timingSafeEqual(supplied, credentials[id])) {
      return new Response("Unauthorized", { status: 401 });
    }
    if (peers.has(id)) return new Response("Already connected", { status: 409 });
    if (server.upgrade(req, { data: { id } })) return;
    return new Response("Upgrade required", { status: 426 });
  }

  const websocket = {
    data: {} as Device,
    maxPayloadLength: 2048,
    idleTimeout: 60,
    sendPings: true,
    backpressureLimit: 16384,
    closeOnBackpressureLimit: true,

    open(ws: Client) {
      const id = ws.data.id;
      if (peers.has(id)) {
        ws.close(1008, "Duplicate");
        return;
      }
      peers.set(id, ws);
      send(id, { type: "ready" });
      presence();
    },

    message(ws: Client, message: string | Buffer) {
      const id = ws.data.id;
      if (peers.get(id) !== ws) return;
      if (typeof message !== "string") {
        // Never queue a backlog of old speech when the other connection slows.
        if (!call?.active || message.byteLength !== AUDIO_BYTES) return;
        const target = peers.get(other(id));
        if (target && target.getBufferedAmount() < 4096) target.sendBinary(message);
        return;
      }

      let m: { type?: unknown; callId?: unknown };
      try {
        m = JSON.parse(message);
      } catch {
        return;
      }
      if (!m || typeof m !== "object" || Array.isArray(m)) return;
      if (m.type === "call.request") return dial(id);
      // Ignore device.status, unknown messages and stale IDs. No telemetry is stored.
      if (!call || m.callId !== call.id) return;
      if (m.type === "call.accept" && !call.active && id === call.to) {
        call.active = true;
        clearTimeout(call.timer);
        const connected = { type: "call.connected", callId: call.id };
        send(call.from, connected);
        send(call.to, connected);
      } else if (m.type === "call.cancel" && id === call.from) {
        // Cancellation can cross acceptance in flight. Always honor the stop.
        end(call.active ? "ended" : "cancelled");
      } else if (m.type === "call.reject" && id === call.to) {
        end(call.active ? "ended" : "rejected");
      } else if (m.type === "call.end" && call.active) {
        end("ended");
      }
    },

    close(ws: Client) {
      const id = ws.data.id;
      if (peers.get(id) !== ws) return;
      peers.delete(id);
      end("disconnected");
      presence();
    },
  };
  return { fetch, websocket };
}
