#pragma once
#include "types.h"

void computeFeat(const WindowJob& w, Feat& f);
Pred ruleClassify(const WindowJob& w, const Feat& f);   // klasik esik tabanli yontem (kiyas icin)
bool aiAvailable();
Pred aiClassify(const WindowJob& w);                    // Edge Impulse modeli (TinyML)
float dropHeightCm(uint16_t ffMs);
