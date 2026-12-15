#include "audio.h"
#include "controls.h"
#include "driver/gpio.h"
#include "driver/i2s_std.h"
#include "esp_err.h"
#include <algorithm>
#include <cmath>
#include <cstring>
// One full-duplex I2S controller, shared 16 kHz clocks, two 32-bit slots.
// Network PCM uses 320 signed 16-bit mono samples per 20 ms packet.
static i2s_chan_handle_t tx=nullptr,rx=nullptr;
static int32_t in[640],out[640];
static int16_t pcm[320];
// Four-frame bounded playback buffer; prefer fresh speech over latency.
static uint8_t queue[4][640];
static unsigned head=0,count=0;
static uint32_t lastVoice=0,toneUntil=0;
static unsigned toneHz=0,phase=0;
static bool voiceSeen=false;
// NPN transistor inverts amplifier SD: GPIO HIGH disables the speaker.
void audioMute(bool mute){gpio_set_level(GPIO_NUM_16,mute);}
void audioBegin(){
 gpio_set_direction(GPIO_NUM_16,GPIO_MODE_OUTPUT);audioMute(true);
 i2s_chan_config_t c=I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0,I2S_ROLE_MASTER);
 c.dma_desc_num=4;c.dma_frame_num=320;
 ESP_ERROR_CHECK(i2s_new_channel(&c,&tx,&rx));
 i2s_std_config_t s={};
 s.clk_cfg=I2S_STD_CLK_DEFAULT_CONFIG(16000);
 s.slot_cfg=I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT,I2S_SLOT_MODE_STEREO);
 s.gpio_cfg.mclk=I2S_GPIO_UNUSED;
 s.gpio_cfg.bclk=GPIO_NUM_19;s.gpio_cfg.ws=GPIO_NUM_18;
 s.gpio_cfg.dout=GPIO_NUM_14;s.gpio_cfg.din=GPIO_NUM_20;
 ESP_ERROR_CHECK(i2s_channel_init_std_mode(tx,&s));ESP_ERROR_CHECK(i2s_channel_init_std_mode(rx,&s));
 ESP_ERROR_CHECK(i2s_channel_enable(tx));ESP_ERROR_CHECK(i2s_channel_enable(rx));
}
// Clear software queues and mute immediately when call state changes.
void audioClear(){head=count=0;voiceSeen=false;toneUntil=0;audioMute(true);}
void audioReceive(const uint8_t* data,size_t len){
 if(len!=640)return;if(count==4){head=(head+1)%4;count--;}
 memcpy(queue[(head+count)%4],data,640);count++;
}
void audioTone(unsigned f,unsigned ms){toneHz=f;toneUntil=nowMs()+ms;phase=0;}
// Called by the main task; DMA read/write waits are bounded to avoid blocking UI.
void audioTick(bool active){
 static uint32_t next=0;auto now=nowMs();if((int32_t)(now-next)<0)return;next=now+20;
 bool tone=toneUntil&&(int32_t)(toneUntil-now)>0,audible=false;
 memset(out,0,sizeof(out));
 if(active&&count){
  int16_t samples[320];memcpy(samples,queue[head],640);head=(head+1)%4;count--;
  for(int i=0;i<320;i++){int32_t v=samples[i];if(std::abs(v)>400)audible=true;out[2*i]=out[2*i+1]=v*16384; /* 25% digital volume cap, not a calibrated SPL limit */}
 }else if(tone){
  for(int i=0;i<320;i++){int32_t v=(int32_t)(std::sin(phase++*6.283185307*toneHz/16000.0)*4000);out[2*i]=out[2*i+1]=v*65536;}
 }
 if(audible){lastVoice=now;voiceSeen=true;}
 audioMute(!(active||tone));
 size_t written=0,read=0;
 i2s_channel_write(tx,out,sizeof(out),&written,5);
 if(i2s_channel_read(rx,in,sizeof(in),&read,5)!=ESP_OK||read!=sizeof(in)||!active)return;
 // Voice switching, NOT acoustic echo cancellation: suppress mic frames during
 // remote speech and a short acoustic tail. Both sides may otherwise echo.
 bool suppress=tone||(voiceSeen&&now-lastVoice<160);
 for(int i=0;i<320;i++){int32_t v=in[2*i]>>16;pcm[i]=suppress?0:(int16_t)std::clamp(v,(int32_t)-32768,(int32_t)32767);}
 sendAudio(reinterpret_cast<const uint8_t*>(pcm),sizeof(pcm));
}
