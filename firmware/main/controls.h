#pragma once
#include <stdint.h>
enum class Gesture {None,Call,End,Restart,Setup};
void controlsBegin();
Gesture controlsTick(bool idle);
bool bootResetRequested();
uint32_t nowMs();
