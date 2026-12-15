#include "network.h"
#include "controls.h"
#include "config_select.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_http_server.h"
#include "esp_websocket_client.h"
#include "esp_crt_bundle.h"
#include "esp_sntp.h"
#include "esp_log.h"
#include "nvs.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "lwip/sockets.h"
#include "lwip/inet.h"
#include <atomic>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <string>
// Wi-Fi and WebSocket callbacks execute in separate tasks. Atomics publish flags;
// queues transfer data to the main task without touching the call state directly.
static std::atomic<bool> ip(false),setup(false),testing(false),lost(false);
static std::atomic<uint32_t> testAt(0);
static uint32_t setupAt=0,retryAt=0;
static wifi_config_t saved={},candidate={};
static esp_websocket_client_handle_t ws=nullptr;
static httpd_handle_t http=nullptr;
static nvs_handle_t nvs;
static bool hasSaved=false;
static QueueHandle_t inbox,submission;
struct Frame{uint8_t opcode;size_t len;uint8_t data[2048];};
static Frame assembly;
static size_t assembled=0;
static char headers[256];
static constexpr char TAG[]="network";
static const char PAGE[]=R"HTML(<!doctype html><meta name="viewport" content="width=device-width,initial-scale=1"><h1>Tefi Phone setup</h1><p>Enter your 2.4 GHz network.</p><form method="post" action="/save"><input name="ssid" required maxlength="32" placeholder="Wi-Fi name"><p><input name="password" type="password" maxlength="63" placeholder="Password"></p><button>Connect</button></form>)HTML";
// Decode the browser’s application/x-www-form-urlencoded submission.
static std::string decode(const std::string& s){
 std::string r;for(size_t i=0;i<s.size();i++){if(s[i]=='+')r+=' ';else if(s[i]=='%'&&i+2<s.size()){char h[]={s[i+1],s[i+2],0};char* end;long v=strtol(h,&end,16);if(*end)return {};r+=(char)v;i+=2;}else r+=s[i];}return r;
}
static std::string field(const std::string& s,const char* key){
 std::string k=std::string(key)+"=";size_t pos=0;
 while(pos<s.size()){size_t e=s.find('&',pos);auto p=s.substr(pos,e==std::string::npos?e:e-pos);if(p.rfind(k,0)==0)return decode(p.substr(k.size()));if(e==std::string::npos)break;pos=e+1;}return {};
}
static esp_err_t root(httpd_req_t* r){return httpd_resp_send(r,PAGE,HTTPD_RESP_USE_STRLEN);}
static esp_err_t save(httpd_req_t* r){
 // Accept provisioning only via the AP interface; reject requests on home LAN.
 int fd=httpd_req_to_sockfd(r);
 struct sockaddr_storage local={};socklen_t n=sizeof(local);
 if(getsockname(fd,(struct sockaddr*)&local,&n)!=0||local.ss_family!=AF_INET||((struct sockaddr_in*)&local)->sin_addr.s_addr!=inet_addr("192.168.4.1"))
 {httpd_resp_set_status(r,"403 Forbidden");return httpd_resp_sendstr(r,"Use setup Wi-Fi");}
 if(r->content_len>512)return httpd_resp_send_err(r,HTTPD_400_BAD_REQUEST,"Too long");
 char body[513]={};size_t off=0;while(off<r->content_len){int got=httpd_req_recv(r,body+off,r->content_len-off);if(got<=0)return ESP_FAIL;off+=got;}
 auto s=field(body,"ssid"),p=field(body,"password");
 if(s.empty()||s.size()>32||p.size()>63||s.find('\0')!=std::string::npos||p.find('\0')!=std::string::npos)return httpd_resp_send_err(r,HTTPD_400_BAD_REQUEST,"Invalid credentials");
 wifi_config_t cfg={};memcpy(cfg.sta.ssid,s.data(),s.size());memcpy(cfg.sta.password,p.data(),p.size());
 cfg.sta.threshold.authmode=WIFI_AUTH_OPEN;
 if(xQueueOverwrite(submission,&cfg)!=pdPASS)return ESP_FAIL;
 return httpd_resp_sendstr(r,"Testing Wi-Fi. Setup network closes on success; retry after 20 seconds if it remains.");
}
// Only DHCP success marks the station usable for the server connection.
static void wifiEvent(void*,esp_event_base_t base,int32_t id,void*){
 if(base==IP_EVENT&&id==IP_EVENT_STA_GOT_IP)ip=true;
 if(base==WIFI_EVENT&&id==WIFI_EVENT_STA_DISCONNECTED)ip=false;
}
// Assemble bounded messages from callback chunks; overflow of control data forces
// reconnect so the phone never continues with an unknown call state.
static void wsEvent(void*,esp_event_base_t,int32_t id,void* arg){
 if(id==WEBSOCKET_EVENT_DISCONNECTED||id==WEBSOCKET_EVENT_ERROR){lost=true;assembled=0;return;}
 if(id!=WEBSOCKET_EVENT_DATA)return;
 auto* e=(esp_websocket_event_data_t*)arg;
 if(e->op_code!=1&&e->op_code!=2)return;
 if(e->payload_len<0||e->payload_len>2048||e->payload_offset<0||e->data_len<0||e->payload_offset+e->data_len>e->payload_len)return;
 if(e->payload_offset==0){assembled=0;assembly.opcode=e->op_code;assembly.len=e->payload_len;}
 if((size_t)e->payload_offset!=assembled)return;
 memcpy(assembly.data+assembled,e->data_ptr,e->data_len);assembled+=e->data_len;
 if(assembled==assembly.len){if(xQueueSend(inbox,&assembly,0)!=pdPASS&&assembly.opcode==1)lost=true;assembled=0;}
}
// Stop and destroy the client from the main task, never its event callback.
static void closeSocket(){
 if(ws){esp_websocket_client_stop(ws);esp_websocket_client_destroy(ws);ws=nullptr;}
 xQueueReset(inbox);lost=false;onSocketLost();
}
static void connectSaved(){
 ip=false;esp_wifi_disconnect();esp_wifi_set_mode(WIFI_MODE_STA);
 if(hasSaved){esp_wifi_set_config(WIFI_IF_STA,&saved);esp_wifi_connect();}
 retryAt=nowMs();
}
void networkBegin(bool erase){
 inbox=xQueueCreate(12,sizeof(Frame));submission=xQueueCreate(1,sizeof(wifi_config_t));configASSERT(inbox&&submission);
 ESP_ERROR_CHECK(nvs_open("tefi",NVS_READWRITE,&nvs));
 if(erase){nvs_erase_key(nvs,"wifi");nvs_commit(nvs);}
 size_t len=sizeof(saved);hasSaved=nvs_get_blob(nvs,"wifi",&saved,&len)==ESP_OK&&len==sizeof(saved);
 ESP_ERROR_CHECK(esp_netif_init());ESP_ERROR_CHECK(esp_event_loop_create_default());
 esp_netif_create_default_wifi_sta();esp_netif_create_default_wifi_ap();
 wifi_init_config_t c=WIFI_INIT_CONFIG_DEFAULT();ESP_ERROR_CHECK(esp_wifi_init(&c));ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
 ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT,ESP_EVENT_ANY_ID,wifiEvent,nullptr));
 ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT,IP_EVENT_STA_GOT_IP,wifiEvent,nullptr));
 ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));ESP_ERROR_CHECK(esp_wifi_start());
 if(hasSaved)connectSaved();else startSetup();
}
// Setup AP is temporary, password protected and limited to one client.
void startSetup(){
 if(setup)return;
 closeSocket();esp_wifi_disconnect();ip=false;testing=false;
 wifi_config_t ap={};snprintf((char*)ap.ap.ssid,sizeof(ap.ap.ssid),"Tefi-Setup-%s",DEVICE_ID);
 memcpy(ap.ap.password,SETUP_PASSWORD,strlen(SETUP_PASSWORD));ap.ap.authmode=WIFI_AUTH_WPA2_PSK;ap.ap.max_connection=1;ap.ap.channel=1;
 ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP,&ap));
 httpd_config_t h=HTTPD_DEFAULT_CONFIG();ESP_ERROR_CHECK(httpd_start(&http,&h));
 httpd_uri_t u={};u.uri="/";u.method=HTTP_GET;u.handler=root;ESP_ERROR_CHECK(httpd_register_uri_handler(http,&u));
 u.uri="/save";u.method=HTTP_POST;u.handler=save;ESP_ERROR_CHECK(httpd_register_uri_handler(http,&u));
 setup=true;setupAt=nowMs();
}
// Preserve previously working credentials unless the replacement has been tested.
void stopSetup(){
 if(http){httpd_stop(http);http=nullptr;}xQueueReset(submission);
 setup=false;testing=false;connectSaved();
}
bool inSetup(){return setup;}
bool wifiOnline(){return ip;}
bool socketOnline(){return ws&&esp_websocket_client_is_connected(ws);}
void networkStop(){closeSocket();if(http){httpd_stop(http);http=nullptr;}esp_wifi_stop();}
bool sendText(const char* text){return socketOnline()&&esp_websocket_client_send_text(ws,text,strlen(text),pdMS_TO_TICKS(100))==(int)strlen(text);}
bool sendBinary(const uint8_t* data,size_t len){return socketOnline()&&esp_websocket_client_send_bin(ws,(const char*)data,len,pdMS_TO_TICKS(5))==(int)len;}
void networkTick(){
 auto now=nowMs();
 if(setup){
  if(xQueueReceive(submission,&candidate,0)==pdPASS){
   esp_wifi_disconnect();ip=false;esp_wifi_set_config(WIFI_IF_STA,&candidate);testing=true;testAt=now;esp_wifi_connect();
  }
  // Require matching SSID and acquired IP before persisting candidate credentials.
  if(testing&&ip){
   wifi_ap_record_t a={};
   if(esp_wifi_sta_get_ap_info(&a)==ESP_OK&&strncmp((char*)a.ssid,(char*)candidate.sta.ssid,32)==0){
    if(nvs_set_blob(nvs,"wifi",&candidate,sizeof(candidate))==ESP_OK&&nvs_commit(nvs)==ESP_OK){saved=candidate;hasSaved=true;stopSetup();return;}
   }
  }
  if(testing&&now-testAt>20000){testing=false;esp_wifi_disconnect();ip=false;}
  if(now-setupAt>300000)stopSetup();return;
 }
 if(!ip){if(ws)closeSocket();if(hasSaved&&now-retryAt>15000)connectSaved();return;}
 if(lost){closeSocket();retryAt=now;}
 if(!ws){
  // SNTP is required before certificate expiry/validity checks; never skip TLS validation.
  if(now-retryAt<3000)return;
  if(!ALLOW_INSECURE_WS&&strncmp(SERVER_URI,"wss://",6)!=0)return;
  if(strncmp(SERVER_URI,"wss://",6)==0&&time(nullptr)<1700000000){
   if(!esp_sntp_enabled()){esp_sntp_setoperatingmode(SNTP_OPMODE_POLL);esp_sntp_setservername(0,(char*)"pool.ntp.org");esp_sntp_init();}return;
  }
  snprintf(headers,sizeof(headers),"Authorization: Bearer %s\r\nX-Device-ID: %s\r\n",DEVICE_TOKEN,DEVICE_ID);
  esp_websocket_client_config_t c={};c.uri=SERVER_URI;c.headers=headers;c.crt_bundle_attach=esp_crt_bundle_attach;c.buffer_size=2048;c.disable_auto_reconnect=true;c.network_timeout_ms=3000;
  ws=esp_websocket_client_init(&c);retryAt=now;
  if(ws){esp_websocket_register_events(ws,WEBSOCKET_EVENT_ANY,wsEvent,nullptr);if(esp_websocket_client_start(ws)!=ESP_OK)closeSocket();}
 }
 // Drop queued frames on disconnect, even if an event arrives during this loop.
 Frame f;for(int i=0;i<8&&!lost&&xQueueReceive(inbox,&f,0)==pdPASS;i++)onSocketMessage(f.opcode,f.data,f.len);
 if(lost){closeSocket();retryAt=nowMs();}
}
