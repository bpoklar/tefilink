#include "config_select.h"
#include "network.h"
#include "controls.h"
#include "audio.h"
#include "driver/gpio.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_sleep.h"
#include "esp_system.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "cJSON.h"
#include <cstring>
#include <cstdio>
#include <string>
// Main task owns call state, LEDs and audio buffers. Network callbacks enqueue events.
enum class State{Idle,Pending,Outgoing,Incoming,Active};
static State state=State::Idle;
static std::string callId;
static bool ready=false,peer=false;
static bool stopping=false;
static uint32_t ringAt=0,pendingAt=0,batteryAt=0,flashAt=0;
static unsigned batteryMv=0,low=0,flashes=0;
static adc_oneshot_unit_handle_t adc=nullptr;
static adc_cali_handle_t cal=nullptr;
static constexpr gpio_num_t LINK=GPIO_NUM_6,CALL=GPIO_NUM_7,BAT=GPIO_NUM_3;
// Reset microphone transmission and playback immediately on loss or hangup.
static void idle(){stopping=false;state=State::Idle;callId.clear();audioClear();}
void onSocketLost(){ready=peer=false;idle();}
static bool control(const char* type){
 if(!ready)return false;
 cJSON* j=cJSON_CreateObject();cJSON_AddStringToObject(j,"type",type);
 if(!callId.empty())cJSON_AddStringToObject(j,"callId",callId.c_str());
 char* p=cJSON_PrintUnformatted(j);bool ok=p&&sendText(p);cJSON_free(p);cJSON_Delete(j);return ok;
}
void sendAudio(const uint8_t* p,size_t n){if(ready&&!stopping&&state==State::Active)sendBinary(p,n);}
void onSocketMessage(uint8_t op,const uint8_t* p,size_t n){
 if(op==2){if(!stopping&&state==State::Active)audioReceive(p,n);return;}
 if(op!=1)return;
 cJSON* j=cJSON_ParseWithLength((const char*)p,n);if(!j)return;
 const char* type=cJSON_GetStringValue(cJSON_GetObjectItem(j,"type"));
 const char* id=cJSON_GetStringValue(cJSON_GetObjectItem(j,"callId"));
 if(type){
  std::string t(type);
  if(t=="ready"){ready=true;idle();}
  else if(t=="peer.status")peer=cJSON_IsTrue(cJSON_GetObjectItem(j,"online"));
  else if(t=="call.incoming"&&id&&state!=State::Active){callId=id;state=State::Incoming;ringAt=nowMs()-2000;}
  else if(t=="call.outgoing"&&id&&state==State::Pending){callId=id;state=State::Outgoing;}
  else if(t=="call.connected"&&id&&callId==id&&!stopping&&(state==State::Incoming||state==State::Outgoing)){audioClear();state=State::Active;}
  else if(t=="call.ended"&&id&&callId==id){idle();audioTone(440,180);}
  else if(t=="call.unavailable"){idle();audioTone(220,350);}
 }
 cJSON_Delete(j);
}
// ADC is opt-in: floating GPIO0 during USB development is not a battery measurement.
static void batteryBegin(){
#if BATTERY_MONITOR_ENABLED
 adc_oneshot_unit_init_cfg_t u={};u.unit_id=ADC_UNIT_1;ESP_ERROR_CHECK(adc_oneshot_new_unit(&u,&adc));
 adc_oneshot_chan_cfg_t c={};c.atten=ADC_ATTEN_DB_12;c.bitwidth=ADC_BITWIDTH_DEFAULT;ESP_ERROR_CHECK(adc_oneshot_config_channel(adc,ADC_CHANNEL_0,&c));
 adc_cali_curve_fitting_config_t f={};f.unit_id=ADC_UNIT_1;f.chan=ADC_CHANNEL_0;f.atten=ADC_ATTEN_DB_12;f.bitwidth=ADC_BITWIDTH_DEFAULT;
 ESP_ERROR_CHECK(adc_cali_create_scheme_curve_fitting(&f,&cal));
#endif
}
// Filter voltage sag and require five low readings before entering deep sleep.
static void batteryTick(){
 if(!adc||!cal||nowMs()-batteryAt<1000)return;batteryAt=nowMs();
 int raw,mv;if(adc_oneshot_read(adc,ADC_CHANNEL_0,&raw)!=ESP_OK||adc_cali_raw_to_voltage(cal,raw,&mv)!=ESP_OK)return;
 unsigned v=mv*2;batteryMv=batteryMv?(batteryMv*3+v)/4:v;
 if(batteryMv<=3000)low++;else low=0;
 if(low>=5){if(state==State::Active)control("call.end");audioMute(true);networkStop();
  // Retain the mute output during sleep where supported; verify on actual hardware.
  gpio_hold_en(GPIO_NUM_16);gpio_deep_sleep_hold_en();
  gpio_set_level(LINK,0);gpio_set_level(CALL,0);gpio_set_level(BAT,0);
  // Not a hardware disconnect. External loads may remain powered.
  esp_deep_sleep_start();
 }
 static uint32_t reported=0;
 if(ready&&nowMs()-reported>=30000){reported=nowMs();char m[96];snprintf(m,sizeof(m),"{\"type\":\"device.status\",\"batteryMv\":%u}",batteryMv);sendText(m);}
}
// Independent LED state machines; no blocking blink delays.
static void leds(){
 auto t=nowMs();
 bool link=inSetup()?(t/125)%2:!wifiOnline()?(t/500)%2:ready?true:(t%3000<100||(t%3000>=250&&t%3000<350));
 bool call=state==State::Active?true:state==State::Incoming?(t/125)%2:state==State::Outgoing||state==State::Pending?(t/500)%2:false;
 bool bat=batteryMv&&batteryMv<=3200?(t/125)%2:batteryMv&&batteryMv<=3400?t%5000<100:false;
 if(flashes){auto e=t-flashAt;if(e>=flashes*500)flashes=0;else bat=e%500<200;}
 gpio_set_level(LINK,link);gpio_set_level(CALL,call);gpio_set_level(BAT,bat);
}
// Button meanings are derived from call state; long presses are decoded separately.
static void gesture(Gesture g){
 if(g==Gesture::Restart){esp_restart();return;}
 if(g==Gesture::Setup){if(!inSetup())startSetup();return;}
 if(inSetup()){if(g==Gesture::End)stopSetup();return;}
 if(g==Gesture::Call){
  if(state==State::Incoming&&!stopping)control("call.accept");
  else if(state==State::Idle){
   if(!ready||!peer){audioTone(220,300);return;}
   if(control("call.request")){state=State::Pending;pendingAt=nowMs();}
  }
 }else if(g==Gesture::End){
  if(state==State::Incoming||state==State::Outgoing||state==State::Active){
   if(stopping)return;
   // Locally stop audio first, then wait for the server to acknowledge termination.
   stopping=true;audioClear();pendingAt=nowMs();
   if(!control(state==State::Incoming?"call.reject":state==State::Outgoing?"call.cancel":"call.end")){networkStop();esp_restart();}
  }
  else if(state==State::Pending){networkStop();esp_restart();}
  else if(batteryMv){flashes=batteryMv>=3950?4:batteryMv>=3750?3:batteryMv>=3500?2:1;flashAt=nowMs();}
 }
}
extern "C" void app_main(){
 gpio_config_t g={};g.pin_bit_mask=(1ULL<<LINK)|(1ULL<<CALL)|(1ULL<<BAT);g.mode=GPIO_MODE_OUTPUT;ESP_ERROR_CHECK(gpio_config(&g));
 gpio_deep_sleep_hold_dis();gpio_hold_dis(GPIO_NUM_16);
 controlsBegin();audioBegin();
 // Refuse malformed tokens, including injected header characters.
 if(strlen(DEVICE_TOKEN)!=64||strspn(DEVICE_TOKEN,"0123456789abcdefABCDEF")!=64||strlen(SETUP_PASSWORD)<8||strlen(SETUP_PASSWORD)>63||(strcmp(DEVICE_ID,"A")&&strcmp(DEVICE_ID,"B"))||!strcmp(SETUP_PASSWORD,"replace-with-unique-password")){
  ESP_LOGE("tefi","Copy config.example.h to config.h and configure device credentials");gpio_set_level(BAT,1);return;
 }
 esp_err_t e=nvs_flash_init();if(e==ESP_ERR_NVS_NO_FREE_PAGES||e==ESP_ERR_NVS_NEW_VERSION_FOUND){ESP_ERROR_CHECK(nvs_flash_erase());e=nvs_flash_init();}ESP_ERROR_CHECK(e);
 batteryBegin();networkBegin(bootResetRequested());
 while(true){
  networkTick();gesture(controlsTick(state==State::Idle));batteryTick();leds();
  // Recover a stalled request or termination instead of remaining stuck indefinitely.
  if((state==State::Pending||stopping)&&nowMs()-pendingAt>5000){networkStop();esp_restart();}
  if(!stopping&&state==State::Incoming&&nowMs()-ringAt>=2000){ringAt=nowMs();audioTone(880,350);}
  audioTick(!stopping&&state==State::Active);vTaskDelay(pdMS_TO_TICKS(1));
 }
}
