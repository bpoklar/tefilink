import { timingSafeEqual } from "node:crypto";
import type { ServerWebSocket } from "bun";
// Exactly two provisioned devices; the relay never accepts arbitrary dial targets.
type Id = "A" | "B";
type Client = ServerWebSocket<{id: Id}>;
type Call = {id:string; from:Id; to:Id; active:boolean; timer:ReturnType<typeof setTimeout>};
const tokens = {A:process.env.DEVICE_A_TOKEN ?? "", B:process.env.DEVICE_B_TOKEN ?? ""};
if(Object.values(tokens).some(t=>! /^[a-f0-9]{64}$/i.test(t)) || tokens.A===tokens.B) throw new Error("Set two distinct 64-hex-character tokens");
// All call mutations occur synchronously on Bun’s event loop. No recordings or database.
const peers = new Map<Id,Client>();
let call: Call | undefined;
const other=(id:Id):Id=>id==="A"?"B":"A";
const send=(id:Id,data:object)=>peers.get(id)?.send(JSON.stringify(data));
function presence(){for(const id of ["A","B"] as const) send(id,{type:"peer.status",online:peers.has(other(id))});}
// Clear the authoritative state before notifying peers, including on timeout/disconnect.
function end(reason:string){
 if(!call)return;
 const old=call; call=undefined; clearTimeout(old.timer);
 for(const id of [old.from,old.to])send(id,{type:"call.ended",callId:old.id,reason});
}
// Compare fixed-length credentials without early byte-by-byte exits.
function authenticated(id:string|null, authorization:string|null):id is Id {
 if(id!=="A"&&id!=="B")return false;
 const supplied=Buffer.from(authorization??"");
 const expected=Buffer.from("Bearer "+tokens[id]);
 return supplied.length===expected.length && timingSafeEqual(supplied,expected);
}
// TLS is terminated by the trusted reverse proxy; do not expose this port publicly.
Bun.serve<{id:Id}>({
 hostname:"0.0.0.0",port:Number(process.env.PORT??8080),
 fetch(req,server){
  const path=new URL(req.url).pathname;
  if(path==="/health")return new Response("ok");
  if(path!=="/connect")return new Response("Not found",{status:404});
  const id=req.headers.get("X-Device-ID");
  if(!authenticated(id,req.headers.get("Authorization")))return new Response("Unauthorized",{status:401});
  if(peers.has(id))return new Response("Already connected",{status:409});
  if(server.upgrade(req,{data:{id}}))return;
  return new Response("Upgrade required",{status:426});
 },
 websocket:{
  maxPayloadLength:2048, idleTimeout:60, sendPings:true, backpressureLimit:16384, closeOnBackpressureLimit:true,
  open(ws){
   const id=ws.data.id;
   if(peers.has(id)){ws.close(1008,"Duplicate");return;}
   peers.set(id,ws);send(id,{type:"ready"});presence();
  },
  message(ws,message){
   const id=ws.data.id;if(peers.get(id)!==ws)return;
   // Only accepted calls may relay exactly one 20 ms PCM frame (640 bytes).
   // Drop audio under backpressure rather than accumulating stale speech.
   if(typeof message!=="string"){
    if(call?.active && message.byteLength===640 && (call.from===id||call.to===id)){
     const target=peers.get(other(id));if(target && target.getBufferedAmount()<4096)target.sendBinary(message);
    }
    return;
   }
   let m: {type?: unknown; callId?: unknown};try{m=JSON.parse(message);}catch{return;}
   if(!m || typeof m!=="object" || Array.isArray(m))return;
   if(m.type==="device.status"){return;} // intentionally not persisted
   if(m.type==="call.request"){
    // Re-send the current authoritative state for duplicate or simultaneous dial requests.
    if(call){send(id,{type:call.active?"call.connected":call.from===id?"call.outgoing":"call.incoming",callId:call.id});return;}
    if(!peers.has(other(id))){send(id,{type:"call.unavailable"});return;}
    const cid=crypto.randomUUID();
    call={id:cid,from:id,to:other(id),active:false,timer:setTimeout(()=>{if(call?.id===cid)end("timeout");},30000)};
    send(id,{type:"call.outgoing",callId:cid});send(other(id),{type:"call.incoming",callId:cid});return;
   }
   // Ignore stale control messages from an earlier call.
   if(!call || m.callId!==call.id)return;
   if(m.type==="call.accept" && !call.active && id===call.to){
    call.active=true;clearTimeout(call.timer);
    for(const p of [call.from,call.to])send(p,{type:"call.connected",callId:call.id});
   }else if(m.type==="call.reject"&&!call.active&&id===call.to)end("rejected");
   else if(m.type==="call.cancel"&&!call.active&&id===call.from)end("cancelled");
   else if(m.type==="call.end"&&call.active)end("ended");
   // A cancel/reject may cross an acceptance in flight. Honor the user’s stop intent.
   else if(call.active&&((m.type==="call.cancel"&&id===call.from)||(m.type==="call.reject"&&id===call.to)))end("ended");
  },
  close(ws){const id=ws.data.id;if(peers.get(id)!==ws)return;peers.delete(id);end("disconnected");presence();}
 }
});
console.log("TefiLink relay listening");
