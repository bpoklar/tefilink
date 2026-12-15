#include "audio.h"
#include <driver/i2s_std.h>
#include <math.h>
static i2s_chan_handle_t tx=nullptr,rx=nullptr;
static bool initialized=false;
static int32_t in[640],out[640];
static int16_t pcm[320];
static uint8_t queue[4][640];
static unsigned head=0,count=0;
static uint32_t lastVoice=0,toneUntil=0;
static unsigned toneHz=0,phase=0;
static bool voiceSeen=false;
bool audioBegin(){
 pinMode(16,OUTPUT);audioMute(true);
 i2s_chan_config_t c=I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0,I2S_ROLE_MASTER);
 if(i2s_new_channel(&c,&tx,&rx)!=ESP_OK)return false;
 i2s_std_config_t s={};
 s.clk_cfg=I2S_STD_CLK_DEFAULT_CONFIG(16000);
 s.slot_cfg=I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT,I2S_SLOT_MODE_STEREO);
 s.gpio_cfg.mclk=I2S_GPIO_UNUSED;
 s.gpio_cfg.bclk=GPIO_NUM_19;s.gpio_cfg.ws=GPIO_NUM_18;
 s.gpio_cfg.dout=GPIO_NUM_14;s.gpio_cfg.din=GPIO_NUM_20;
 if(i2s_channel_init_std_mode(tx,&s)!=ESP_OK||i2s_channel_init_std_mode(rx,&s)!=ESP_OK)return false;
 if(i2s_channel_enable(tx)!=ESP_OK||i2s_channel_enable(rx)!=ESP_OK)return false;
 initialized=true;return true;
}
void audioMute(bool mute){digitalWrite(16,mute?HIGH:LOW);}
void audioClear(){head=count=0;voiceSeen=false;toneUntil=0;audioMute(true);}
void audioReceive(const uint8_t* data,size_t len){
 if(len!=640)return;
 if(count==4){head=(head+1)%4;count--;}
 memcpy(queue[(head+count)%4],data,640);count++;
}
void audioTone(unsigned f,unsigned ms){toneHz=f;toneUntil=millis()+ms;phase=0;}
void audioTick(bool active){
 if(!initialized)return;
 static uint32_t next=0;
 uint32_t now=millis();
 if((int32_t)(now-next)<0)return;
 next=now+20;
 bool tone=(int32_t)(toneUntil-now)>0;
 bool audible=false;
 memset(out,0,sizeof(out));
 if(active&&count){
  int16_t samples[320];memcpy(samples,queue[head],640);head=(head+1)%4;count--;
  for(int i=0;i<320;i++){
   int32_t v=samples[i];if(abs(v)>400)audible=true;
   // Conservative digital volume cap: 25% of received full scale.
   out[2*i]=out[2*i+1]=v*16384;
  }
 }else if(tone){
  for(int i=0;i<320;i++){int32_t v=(int32_t)(sin(phase++*6.283185307*toneHz/16000.0)*4000);out[2*i]=out[2*i+1]=v*65536;}
 }
 if(audible){lastVoice=now;voiceSeen=true;}
 audioMute(!(active||tone));
 size_t written=0,read=0;
 i2s_channel_write(tx,out,sizeof(out),&written,0);
 if(i2s_channel_read(rx,in,sizeof(in),&read,0)!=ESP_OK||read!=sizeof(in))return;
 if(!active)return;
 bool suppress=tone||(voiceSeen&&(uint32_t)(now-lastVoice)<160);
 for(int i=0;i<320;i++){
  int32_t v=in[2*i]>>14;
  pcm[i]=suppress?0:(int16_t)constrain(v,-32768,32767);
 }
 sendAudio(reinterpret_cast<const uint8_t*>(pcm),sizeof(pcm));
}
