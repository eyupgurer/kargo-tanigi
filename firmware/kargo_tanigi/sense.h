#pragma once
#include "types.h"
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

extern QueueHandle_t g_winQ;      // WindowJob kuyrugu (olcum gorevi -> ana dongu)
extern volatile uint32_t g_gaps;  // ornek kaybi sayaci

void senseBegin();                // kuyrugu ve 100 Hz olcum gorevini baslatir
