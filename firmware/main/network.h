#pragma once
#include <stdint.h>
#include <stddef.h>
// Main-task-only network API; callbacks communicate through bounded queues.
void networkBegin(bool erase);
void networkTick();
void startSetup();
void stopSetup();
void networkStop();
void networkReconnect();
bool inSetup();
bool wifiOnline();
bool socketOnline();
bool sendText(const char* text);
bool sendBinary(const uint8_t* data,size_t len);
// Called only from the main task.
void onSocketMessage(uint8_t opcode,const uint8_t* data,size_t len);
void onSocketLost();
