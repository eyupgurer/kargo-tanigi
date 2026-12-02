// OLED ekran (SSD1306, 128x64). Ekran yalnizca ASCII yazar; Turkce harf kullanilmaz.
#include "ui.h"
#include "config.h"
#include "types.h"
#include "net.h"
#include "store.h"
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

// Son iki parametre: I2C hizi cizim sirasinda ve sonrasinda 400 kHz kalsin
// (varsayilan 100 kHz'e dusurur, bu da MPU6050 okumasini yavaslatir)
static Adafruit_SSD1306 oled(128, 64, &Wire, -1, 400000UL, 400000UL);
static bool ok = false;
static uint32_t tLast = 0;

void uiBegin() {
  Wire.beginTransmission(OLED_ADDR);
  if (Wire.endTransmission() != 0) { Serial.println("[ekran] OLED bulunamadi"); return; }
  ok = oled.begin(SSD1306_SWITCHCAPVCC, OLED_ADDR, false, false);
  if (!ok) return;
  oled.clearDisplay();
  oled.setTextColor(SSD1306_WHITE);
  oled.setTextSize(2);
  oled.setCursor(0, 8);
  oled.print("Kargo");
  oled.setCursor(0, 30);
  oled.print("Tanigi");
  oled.display();
}

void uiLoop() {
  if (!ok || millis() - tLast < 500) return;
  tLast = millis();
  int puan = 100 - (int)(app.penSum + 0.5f);
  if (puan < 0) puan = 0;
  oled.clearDisplay();
  oled.setTextSize(1);
  oled.setCursor(0, 0);
  if (app.mode != MODE_RUN) {
    oled.printf("VERI KAYDI\n\nEtiket: %s\nPencere: %lu\n\n%s", app.recLabel, (unsigned long)app.recCount, netApSsid());
    oled.display();
    return;
  }
  oled.printf("%s  %s%s%s", app.devId, netApOn() ? "AP " : "", netStaConnected() ? "W " : "", netMqttConnected() ? "M" : "");
  oled.setTextSize(2);
  oled.setCursor(0, 12);
  oled.printf("Puan %d", puan);
  oled.setTextSize(1);
  oled.setCursor(0, 32);
  oled.printf("%s / %s%s\n", clsName(app.durum), app.yon ? app.yon : "-", app.isik ? " ACIK" : "");
  if (app.dhtOk) oled.printf("%.0fC %%%.0f  bekl:%lu\n", app.temp, app.hum, (unsigned long)(storeLastSeq() - storeAcked()));
  else oled.printf("DHT yok  bekl:%lu\n", (unsigned long)(storeLastSeq() - storeAcked()));
  if (!app.imuOk) oled.print("MPU6050 YOK!");
  else if (app.evalGt[0]) oled.printf("TEST: %s (%lu)", app.evalGt, (unsigned long)app.evalCount);
  else oled.print(app.sonOlay);
  oled.display();
}
