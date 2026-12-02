#pragma once
#include <Arduino.h>

struct ImuSample { int16_t v[6]; };   // ax, ay, az, gx, gy, gz (ham)

bool    imuBegin();
uint8_t imuWhoAmI();
bool    imuFifoMode();
// En cok maxN ornek okur. Donus: okunan ornek sayisi, -1 = FIFO tasti (ornek kaybi)
int     imuRead(ImuSample* out, int maxN);
