#pragma once
enum class Gesture {None,Call,End,Restart,Setup};
void controlsBegin();
Gesture controlsTick(bool idle);
bool bootResetRequested();
