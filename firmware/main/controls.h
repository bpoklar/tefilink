#pragma once
#include <stdint.h>
// A completed, debounced user gesture (not a raw GPIO edge).
enum class Gesture {None,Call,End,Restart,Setup};
void controlsBegin();
Gesture controlsTick(bool idle);
bool bootResetRequested();
uint32_t nowMs();
