#include "controls.h"
#include "driver/gpio.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
// Unsigned elapsed-time arithmetic remains valid across millisecond counter wrap.
uint32_t nowMs(){return (uint32_t)(esp_timer_get_time()/1000);}
static constexpr gpio_num_t CALL=GPIO_NUM_1,END=GPIO_NUM_2;
void controlsBegin(){
 gpio_config_t c={};c.pin_bit_mask=(1ULL<<CALL)|(1ULL<<END);c.mode=GPIO_MODE_INPUT;c.pull_up_en=GPIO_PULLUP_ENABLE;gpio_config(&c);
}
// Active-low switches, using the internal pull-ups and a two-bit mask.
static int buttons(){return (!gpio_get_level(CALL)?1:0)|(!gpio_get_level(END)?2:0);}
// Require a deliberate boot-time chord; only Wi-Fi credentials are erased.
bool bootResetRequested(){
 if(buttons()!=3)return false;
 auto start=nowMs();
 while(buttons()==3){if(nowMs()-start>=15000){while(buttons())vTaskDelay(pdMS_TO_TICKS(20));return true;}vTaskDelay(pdMS_TO_TICKS(10));}
 return false;
}
// Debounce 30 ms, issue short gestures on release, suppress singles after chords.
// Maintenance gestures only work while idle.
Gesture controlsTick(bool idle){
 static int raw=0,stable=0,seen=0;
 static uint32_t changed=0,started=0,chordAt=0;
 static bool consumed=false;
 auto now=nowMs();int b=buttons();
 if(b!=raw){raw=b;changed=now;}
 if(now-changed>=30&&stable!=raw){
  int old=stable;stable=raw;
  if(!old&&stable){started=now;seen=stable;consumed=false;}
  seen|=stable;if(stable==3)chordAt=now;
  if(!stable&&!consumed){if(seen==1)return Gesture::Call;if(seen==2)return Gesture::End;}
 }
 if(idle&&!consumed&&stable==3&&now-chordAt>=5000){consumed=true;return Gesture::Setup;}
 if(idle&&!consumed&&stable==2&&seen==2&&now-started>=8000){consumed=true;return Gesture::Restart;}
 return Gesture::None;
}
