#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <Preferences.h>
#include <WebSocketsClient.h>
#include <ArduinoJson.h>
#include <esp_sleep.h>
#include <time.h>
#include "config.h"
#include "audio.h"
#include "controls.h"

enum class State { Idle, Pending, Outgoing, Incoming, Active };
static State state=State::Idle;
static String callId,ssid,password,newSsid,newPassword,headers;
static Preferences prefs;
static WebServer portal(80);
static DNSServer dns;
static WebSocketsClient ws;
static bool setupMode=false,testingWifi=false,ready=false,wsStarted=false,peerOnline=false;
static uint32_t setupAt=0,testAt=0,lastRetry=0,lastBattery=0,lastRing=0,lastReport=0,flashAt=0;
static unsigned flashes=0,batteryMv=0,lowSamples=0;
static constexpr int LINK=6,CALL_LED=7,BAT=3;

static void sendControl(const char* type){
 if(!ready)return;
 JsonDocument d;d["type"]=type;
 if(callId.length())d["callId"]=callId;
 String msg;serializeJson(d,msg);ws.sendTXT(msg);
}
void sendAudio(const uint8_t* data,size_t len){
 if(ready&&state==State::Active)ws.sendBIN(const_cast<uint8_t*>(data),len);
}
static void idle(){state=State::Idle;callId="";audioClear();}
static void stopSocket(){ready=false;wsStarted=false;ws.disconnect();idle();}
static void connectWifi(){
 WiFi.mode(WIFI_STA);
 if(ssid.length())WiFi.begin(ssid.c_str(),password.c_str());
 lastRetry=millis();
}
static void stopSetup(){
 dns.stop();portal.stop();WiFi.softAPdisconnect(true);
 setupMode=false;testingWifi=false;connectWifi();
}
static const char PAGE[]=R"HTML(<!doctype html><meta name="viewport" content="width=device-width,initial-scale=1"><title>Tefi Phone setup</title><h1>Tefi Phone</h1><p>Enter your 2.4 GHz home Wi-Fi details.</p><form method="post" action="/save"><label>Network <input name="ssid" required maxlength="32"></label><p><label>Password <input type="password" name="password" maxlength="63"></label></p><button>Connect</button></form><p><a href="/status">Connection status</a></p>)HTML";
static void startSetup(){
 stopSocket();WiFi.disconnect();WiFi.mode(WIFI_AP_STA);
 String ap=String("Tefi-Setup-")+DEVICE_ID;
 if(strlen(SETUP_PASSWORD)<8||!WiFi.softAP(ap.c_str(),SETUP_PASSWORD)){connectWifi();return;}
 setupMode=true;testingWifi=false;setupAt=millis();
 dns.start(53,"*",WiFi.softAPIP());portal.begin();
 audioTone(880,150);
}
static void configurePortal(){
 portal.on("/",HTTP_GET,[]{portal.send(200,"text/html",PAGE);});
 portal.on("/save",HTTP_POST,[]{
  String s=portal.arg("ssid"),p=portal.arg("password");
  if(!setupMode||s.isEmpty()||s.length()>32||p.length()>63){portal.send(400,"text/plain","Invalid Wi-Fi settings");return;}
  newSsid=s;newPassword=p;testingWifi=true;testAt=millis();
  WiFi.begin(s.c_str(),p.c_str());
  portal.send(200,"text/html","Testing connection. <a href='/status'>Check status</a>. Setup network closes on success.");
 });
 portal.on("/status",HTTP_GET,[]{portal.send(200,"text/plain",testingWifi?"Testing Wi-Fi":"Enter credentials or retry");});
 portal.onNotFound([]{portal.sendHeader("Location","http://192.168.4.1/");portal.send(302,"text/plain","");});
}
static void socketEvent(WStype_t t,uint8_t* payload,size_t length){
 if(t==WStype_DISCONNECTED){ready=false;peerOnline=false;idle();return;}
 if(t==WStype_BIN){if(state==State::Active)audioReceive(payload,length);return;}
 if(t!=WStype_TEXT)return;
 JsonDocument d;if(deserializeJson(d,payload,length))return;
 String type=d["type"]|"",id=d["callId"]|"";
 if(type=="ready"){ready=true;idle();}
 else if(type=="peer.status")peerOnline=d["online"]|false;
 else if(type=="call.incoming"&&state!=State::Active){callId=id;state=State::Incoming;lastRing=millis()-2000;}
 else if(type=="call.outgoing"&&state==State::Pending){callId=id;state=State::Outgoing;}
 else if(type=="call.connected"&&id==callId&&id.length()){audioClear();state=State::Active;}
 else if(type=="call.ended"&&id==callId){idle();audioTone(440,180);}
 else if(type=="call.unavailable"){idle();audioTone(220,350);}
}
static void networkTick(){
 uint32_t now=millis();
 if(setupMode){
  dns.processNextRequest();portal.handleClient();
  if(testingWifi&&WiFi.status()==WL_CONNECTED&&WiFi.SSID()==newSsid){
   ssid=newSsid;password=newPassword;prefs.putString("ssid",ssid);prefs.putString("password",password);stopSetup();return;
  }
  if(testingWifi&&now-testAt>20000){testingWifi=false;WiFi.disconnect();}
  if(now-setupAt>300000)stopSetup();
  return;
 }
 if(WiFi.status()!=WL_CONNECTED){
  if(wsStarted)stopSocket();
  if(ssid.length()&&now-lastRetry>15000)connectWifi();
  return;
 }
 if(!wsStarted){
 #if USE_TLS
  if(time(nullptr)<1700000000){static uint32_t lastNtp=0;if(!lastNtp||now-lastNtp>30000){configTime(0,0,"pool.ntp.org","time.nist.gov");lastNtp=now;}return;}
  ws.beginSSL(SERVER_HOST,SERVER_PORT,SERVER_PATH,ROOT_CA);
 #else
  ws.begin(SERVER_HOST,SERVER_PORT,SERVER_PATH);
 #endif
  headers=String("Authorization: Bearer ")+DEVICE_TOKEN+"\r\nX-Device-ID: "+DEVICE_ID+"\r\n";
  ws.setExtraHeaders(headers.c_str());ws.onEvent(socketEvent);ws.setReconnectInterval(5000);
  ws.enableHeartbeat(15000,3000,2);wsStarted=true;
 }
 ws.loop();
}
static void batteryTick(){
 uint32_t now=millis();
 if(now-lastBattery<1000)return;
 lastBattery=now;
 unsigned mv=analogReadMilliVolts(0)*2;
 // USB-only bench: floating ADC is not a valid battery measurement.
 if(mv<1000||mv>4500){batteryMv=0;lowSamples=0;return;}
 batteryMv=batteryMv?(batteryMv*3+mv)/4:mv;
 if(batteryMv<=3000)lowSamples++;else lowSamples=0;
 if(lowSamples>=5){
  if(state==State::Active)sendControl("call.end");
  stopSocket();WiFi.mode(WIFI_OFF);audioMute(true);
  digitalWrite(LINK,LOW);digitalWrite(CALL_LED,LOW);digitalWrite(BAT,LOW);
  // NOT physical isolation. Switch off and recharge before restarting.
  esp_deep_sleep_start();
 }
 if(ready&&now-lastReport>=30000){
  lastReport=now;JsonDocument d;d["type"]="device.status";d["batteryMv"]=batteryMv;
  String m;serializeJson(d,m);ws.sendTXT(m);
 }
}
static void ledTick(){
 uint32_t t=millis();
 bool link=setupMode?(t/125)%2:WiFi.status()!=WL_CONNECTED?(t/500)%2:ready?true:(t%3000<100||(t%3000>=250&&t%3000<350));
 bool call=state==State::Active?true:state==State::Incoming?(t/125)%2:state==State::Outgoing||state==State::Pending?(t/500)%2:false;
 bool bat=batteryMv&&batteryMv<=3200?(t/125)%2:batteryMv&&batteryMv<=3400?t%5000<100:false;
 if(flashes){uint32_t elapsed=t-flashAt;if(elapsed>=flashes*500)flashes=0;else bat=elapsed%500<200;}
 digitalWrite(LINK,link);digitalWrite(CALL_LED,call);digitalWrite(BAT,bat);
}
static void handle(Gesture g){
 if(g==Gesture::None)return;
 if(g==Gesture::Restart){ESP.restart();return;}
 if(g==Gesture::Setup){if(!setupMode)startSetup();return;}
 if(setupMode){if(g==Gesture::End)stopSetup();return;}
 if(g==Gesture::Call){
  if(state==State::Incoming)sendControl("call.accept");
  else if(state==State::Idle){
   if(!ready||!peerOnline){audioTone(220,300);return;}
   sendControl("call.request");state=State::Pending;
  }
 }else if(g==Gesture::End){
  if(state==State::Incoming)sendControl("call.reject");
  else if(state==State::Outgoing)sendControl("call.cancel");
  else if(state==State::Active)sendControl("call.end");
  else if(state==State::Pending){stopSocket();}
  else if(batteryMv){flashes=batteryMv>=3950?4:batteryMv>=3750?3:batteryMv>=3500?2:1;flashAt=millis();}
 }
}
void setup(){
 Serial.begin(115200);
 for(int pin:{LINK,CALL_LED,BAT}){pinMode(pin,OUTPUT);digitalWrite(pin,LOW);}
 controlsBegin();prefs.begin("tefi",false);
 if(bootResetRequested())prefs.clear();
 ssid=prefs.getString("ssid","");password=prefs.getString("password","");
 analogReadResolution(12);analogSetPinAttenuation(0,ADC_11db);
 if(!audioBegin()){digitalWrite(BAT,HIGH);while(true)delay(1000);}
 configurePortal();
 if(ssid.length())connectWifi();else startSetup();
}
void loop(){
 networkTick();handle(controlsTick(state==State::Idle));
 batteryTick();ledTick();
 if(state==State::Incoming&&millis()-lastRing>=2000){lastRing=millis();audioTone(880,350);}
 audioTick(state==State::Active);
 delay(1);
}
