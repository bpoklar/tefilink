#include "controls.h"
#include <Arduino.h>
static constexpr int CALL=1,END=2;
void controlsBegin(){pinMode(CALL,INPUT_PULLUP);pinMode(END,INPUT_PULLUP);}
bool bootResetRequested(){
 if(digitalRead(CALL)||digitalRead(END))return false;
 uint32_t start=millis();
 while(!digitalRead(CALL)&&!digitalRead(END)){
  if(millis()-start>=15000)return true;
  delay(10);
 }
 return false;
}
Gesture controlsTick(bool idle){
 static int raw=0,stable=0,seen=0;
 static uint32_t changed=0,started=0,chordAt=0;
 static bool consumed=false;
 uint32_t now=millis();
 int b=(!digitalRead(CALL)?1:0)|(!digitalRead(END)?2:0);
 if(b!=raw){raw=b;changed=now;}
 if(now-changed>=30&&stable!=raw){
  int old=stable;stable=raw;
  if(!old&&stable){started=now;seen=stable;consumed=false;}
  seen|=stable;
  if(stable==3)chordAt=now;
  if(!stable&&!consumed){
   if(seen==1)return Gesture::Call;
   if(seen==2)return Gesture::End;
  }
 }
 if(idle&&!consumed&&stable==3&&now-chordAt>=5000){consumed=true;return Gesture::Setup;}
 if(idle&&!consumed&&stable==2&&seen==2&&now-started>=8000){consumed=true;return Gesture::Restart;}
 return Gesture::None;
}
