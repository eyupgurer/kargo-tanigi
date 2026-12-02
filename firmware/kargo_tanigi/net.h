#pragma once
#include <Arduino.h>

void netBegin();
void netLoop();
void netApRequest();          // AP_ALWAYS_ON=0 iken: AP'yi AP_ON_MINUTES dakika ac
bool netStaConnected();
bool netMqttConnected();
bool netApOn();
const char* netApSsid();
