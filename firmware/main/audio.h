#pragma once
#include <stdint.h>
#include <stddef.h>
void audioBegin();
void audioMute(bool mute);
void audioTick(bool active);
void audioReceive(const uint8_t* data,size_t len);
void audioClear();
void audioTone(unsigned frequency,unsigned durationMs);
void sendAudio(const uint8_t* data,size_t len);
