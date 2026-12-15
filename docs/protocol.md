# Controls and protocol

| State | Green short | Red short |
|---|---|---|
| Idle | Call | Battery flashes |
| Incoming | Accept | Reject |
| Outgoing | Ignore | Cancel |
| Active | Ignore | End |
| Setup | Ignore | Exit |

Both buttons held 5 seconds while idle: Wi-Fi provisioning. Red held 8 seconds while idle: restart. Both held during boot for 15 seconds: clear Wi-Fi credentials (pairing remains compiled in). Short actions occur on release; chords suppress singles.

| LED | Pattern | Meaning |
|---|---|---|
| Green | solid / slow / double / fast | server online / Wi-Fi connecting / server disconnected / setup |
| Blue | off / slow / fast / solid | idle / outgoing / incoming / active |
| Red | off / brief periodic / fast | normal / low / critical |
| Red | 1–4 flashes on request | approximate charge band |

Charging LEDs are on the charger module. 

## Network protocol

WebSocket /connect with Authorization: Bearer TOKEN and X-Device-ID: A or B. Use WSS with validated CA outside local bench tests. Server is authoritative, one session per device. JSON control messages use type and callId (server generated). Binary audio is 640 bytes, signed little-endian PCM mono, 16 kHz, 20 ms. No binary frames before call.connected. A single WebSocket orders control and audio; stale frames are discarded at state changes. Server rejects oversized messages and ends calls on disconnect or 30-second unanswered timeout.

```mermaid
sequenceDiagram
 participant A as Phone A
 participant S as Bun
 participant B as Phone B
 A->>S: call.request
 S->>A: call.outgoing (callId)
 S->>B: call.incoming (callId)
 B->>S: call.accept (callId)
 S->>A: call.connected
 S->>B: call.connected
 A->>S: PCM
 S->>B: PCM
 B->>S: PCM
 S->>A: PCM
 A->>S: call.end
 S->>A: call.ended
 S->>B: call.ended
```

Other events: call.reject, call.cancel, call.unavailable, peer.status, device.status (batteryMv), ready. Invalid or stale call IDs are ignored. Simultaneous dial: first valid request wins; the second caller receives incoming state. Audio is not stored. TLS is hop-to-server encryption, not end-to-end encryption. The server operator must be trusted.
