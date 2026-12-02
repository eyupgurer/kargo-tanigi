#pragma once
#include <Arduino.h>
#include "types.h"

void     storeBegin();
// Olay kuyruguna bir satir ekler. body: "\"k\":\"olay\",..." (suslu parantezsiz JSON alanlari)
bool     logEvent(bool important, const char* fmt, ...) __attribute__((format(printf, 2, 3)));
void     storeNewTrip();
uint32_t storeLastSeq();
uint32_t storeAcked();
void     storeSetAcked(uint32_t seq, bool persist);
uint32_t storeGeneration();              // yeni yolculukta artar (okuyucular sifirlansin diye)
size_t   storeEventsSize();
// pos konumundan bir satir okur, pos'u ilerletir. Dosya sonunda false.
bool     storeReadLine(size_t& pos, char* buf, size_t n);

// Ham veri kaydi (egitim verisi)
bool     recAppend(const char* label, const WindowJob& w);
// Test kaydi (degerlendirme)
void     evalAppend(const WindowJob& w, const char* gt, Pred ai, Pred rule);

#define EVENTS_PATH "/ev.jsonl"
#define EVAL_PATH   "/eval.csv"
#define REC_DIR     "/rec"
