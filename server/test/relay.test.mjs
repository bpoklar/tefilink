import assert from "node:assert/strict";
import { createRelay } from "../src/relay.ts";
const { test } = await import(typeof Bun === "undefined" ? "node:test" : "bun:test");

const a = "a".repeat(64), b = "b".repeat(64);
const audio = Buffer.alloc(640, 42);

function phone(id) {
  return {
    data: { id }, messages: [], audio: [], buffered: 0,
    send(text) { this.messages.push(JSON.parse(text)); },
    sendBinary(packet) { this.audio.push(packet); },
    getBufferedAmount() { return this.buffered; },
    close(code) { this.closeCode = code; },
    last() { return this.messages.at(-1); },
  };
}

function pair() {
  const { websocket: ws } = createRelay(a, b);
  const A = phone("A"), B = phone("B");
  ws.open(A);
  ws.open(B);
  function send(p, type, callId) { ws.message(p, JSON.stringify({ type, callId })); }
  function dial() {
    send(A, "call.request");
    assert.equal(A.last().type, "call.outgoing");
    assert.equal(B.last().type, "call.incoming");
    assert.equal(A.last().callId, B.last().callId);
    return A.last().callId;
  }
  return { A, B, ws, send, dial };
}

test("refuses missing, malformed or reused credentials", () => {
  for (const token of [undefined, "invalid", "x".repeat(64), a, a.toUpperCase()]) {
    assert.throws(() => createRelay(a, token));
  }
});

test("health, authentication and upgrade responses", async () => {
  const { fetch, websocket } = createRelay(a, b);
  const request = (path, id = "A", token = a) => new Request("http://localhost/" + path, {
    headers: { "X-Device-ID": id, Authorization: "Bearer " + token },
  });
  assert.equal(await fetch(request("health")).text(), "ok");
  assert.equal(fetch(request("missing")).status, 404);
  assert.equal(fetch(request("connect", "C")).status, 401);
  assert.equal(fetch(request("connect", "A", b)).status, 401);
  assert.equal(fetch(request("connect", "A", "")).status, 401);
  assert.equal(fetch(request("connect"), { upgrade: () => false }).status, 426);
  assert.equal(fetch(request("connect"), {
    upgrade(_, options) { assert.equal(options.data.id, "A"); return true; },
  }), undefined);
  websocket.open(phone("A"));
  assert.equal(fetch(request("connect")).status, 409);
});

test("only the recipient can accept and only active calls carry valid audio", () => {
  const { A, B, ws, send, dial } = pair();
  ws.message(A, audio);
  const id = dial();
  send(A, "call.accept", id);
  send(B, "call.accept", "old");
  for (const bad of ["null", "{", "[]", "false"]) ws.message(B, bad);
  ws.message(A, audio);
  assert.equal(B.audio.length, 0);
  send(B, "call.accept", id);
  assert.equal(A.last().type, "call.connected");
  ws.message(A, Buffer.alloc(639));
  B.buffered = 4096;
  ws.message(A, audio);
  B.buffered = 0;
  ws.message(A, audio);
  ws.message(B, audio);
  assert.deepEqual(A.audio, [audio]);
  assert.deepEqual(B.audio, [audio]);
  send(A, "call.end", id);
  ws.message(A, audio);
  assert.equal(B.audio.length, 1);
  assert.equal(B.last().reason, "ended");
});

test("simultaneous dial, duplicate socket and cancellation crossing accept", () => {
  const { A, B, ws, send, dial } = pair();
  const id = dial();
  send(B, "call.request");
  assert.deepEqual(B.last(), { type: "call.incoming", callId: id });
  const duplicate = phone("B");
  ws.open(duplicate);
  assert.equal(duplicate.closeCode, 1008);
  ws.close(duplicate);
  send(B, "call.accept", id);
  assert.equal(A.last().type, "call.connected");
  send(A, "call.cancel", id);
  assert.equal(B.last().reason, "ended");
});

test("only the correct peer can cancel or reject, stale requests have no effect", () => {
  const { A, B, send, dial } = pair();
  const first = dial();
  send(B, "call.cancel", first);
  send(A, "call.reject", first);
  send(B, "call.reject", first);
  assert.equal(A.last().reason, "rejected");
  const second = dial();
  send(A, "call.cancel", first);
  assert.equal(B.last().type, "call.incoming");
  send(A, "call.cancel", second);
  assert.equal(B.last().reason, "cancelled");
});

test("disconnect clears the call and reconnect does not resume it", () => {
  const { A, B, ws, send, dial } = pair();
  const id = dial();
  send(B, "call.accept", id);
  ws.close(B);
  assert.equal(A.messages.at(-2).reason, "disconnected");
  assert.equal(A.last().online, false);
  send(A, "call.request");
  assert.equal(A.last().type, "call.unavailable");
  const replacement = phone("B");
  ws.open(replacement);
  ws.message(A, audio);
  ws.message(B, audio);
  assert.equal(A.last().online, true);
  assert.equal(replacement.audio.length + A.audio.length, 0);
});
