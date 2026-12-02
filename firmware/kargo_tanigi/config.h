// =====================================================================
//  Kargo Tanigi - AYARLAR
//  Degistirmeniz gereken her sey bu dosyada. Diger dosyalara dokunmadan
//  once burayi doldurun.
// =====================================================================
#pragma once
#include <Arduino.h>

#define FW_VERSION "1.0"

// ---------------- PINLER (38 pinli ESP32 DevKitC / WROOM-32) ----------
#define PIN_SDA        21   // MPU6050 + OLED ortak I2C hatti
#define PIN_SCL        22
#define PIN_DHT        4    // DHT11 DATA
#define PIN_LIGHT_DO   27   // LM393 isik modulu DO (dijital cikis)
#define PIN_LIGHT_AO   34   // LM393 AO (analog). Modulde AO pini yoksa -1 yapin
#define PIN_BUTTON     0    // Kart uzerindeki BOOT tusu (3 sn basili tut = yeni yolculuk)

// LM393 modullerinde isik VARKEN DO genelde LOW olur. Sizinki tersse 0 yapin.
#define LIGHT_DO_ACTIVE_LOW 1

// ---------------- I2C ADRESLERI ---------------------------------------
#define OLED_ADDR      0x3C
#define MPU_ADDR       0x68  // AD0 pini 3V3'e bagliysa 0x69

// Kutunun icinde sensorun hangi ekseni YUKARI bakiyor?
// MPU6050 karti yatay ve cipli yuzu yukari bakacak sekilde yapistirilirsa: eksen 2 (Z), isaret +1
#define UP_AXIS        2     // 0=X 1=Y 2=Z
#define UP_SIGN        (+1)

// ---------------- WiFi -------------------------------------------------
// Cihazin kendi actigi ag (alici telefonuyla buna baglanip raporu gorur)
#define AP_SSID_PREFIX "KargoTanigi-"
#define AP_PASS        ""          // bos = sifresiz. Sifre koyacaksaniz en az 8 karakter
// 1: AP hep acik (onerilen: powerbank'in dusuk akimda kapanmasini da onler)
// 0: AP yalnizca kutu acilinca / tusa basilinca AP_ON_MINUTES dakika acilir
#define AP_ALWAYS_ON   1
#define AP_ON_MINUTES  15

// Bilinen aglar: cihaz bunlardan birini gorunce baglanir ve kuyrugu sunucuya aktarir
struct KnownNet { const char* ssid; const char* pass; };
// Ag adlari/sifreleri ve MQTT_HOST "gizli.h" icindedir (ornek: gizli.ornek.h).
#if __has_include("gizli.h")
#include "gizli.h"
#else
#define WIFI_NETS { "TELEFON_HOTSPOT_ADI", "hotspot_sifresi" },
#define MQTT_HOST "192.168.1.100"
#endif
static const KnownNet KNOWN_NETS[] = { WIFI_NETS };
#define WIFI_SCAN_PERIOD_MS 30000

// ---------------- MQTT -------------------------------------------------
// Sunucunun (Mosquitto'nun calistigi bilgisayarin) ayni agdaki IP adresi
#define MQTT_PORT      1883
#define MQTT_USER      ""
#define MQTT_PASS      ""

// ---------------- YAPAY ZEKA (Edge Impulse) ---------------------------
// Modeli egitip Arduino kutuphanesi olarak kurduktan sonra 1 yapin.
// 0 iken cihaz esik tabanli (kural) siniflandiriciyla calisir; boylece
// model hazir olmadan da tum sistemi deneyebilirsiniz.
#define USE_EDGE_IMPULSE 0
// Edge Impulse'in urettigi baslik dosyasi (proje adiniza gore degisir)
#define EI_HEADER      <kargo_tanigi_inferencing.h>
#define AI_MIN_CONF    0.60f   // en yuksek sinif olasiligi bunun altindaysa "bilinmeyen"
#define AI_ANOM_THRESH 0.30f   // anomali skoru bunun ustundeyse "bilinmeyen" (verinize gore ayarlayin)

// ---------------- OLCUM / TETIKLEME -----------------------------------
#define ACC_LSB_PER_G    2048.0f  // +-16 g
#define GYR_LSB_PER_DPS  16.4f    // +-2000 derece/sn
#define FF_TRIG_G        0.40f    // |a| bunun altinda 30 ms kalirsa: serbest dusus tetigi
#define FF_MEAS_G        0.45f    // dusme suresi olcumunde kullanilan esik
#define IMPACT_TRIG_G    2.50f    // darbe tetigi
#define GYRO_TRIG_DPS    250.0f   // 50 ms boyunca bunun ustunde donus: devrilme tetigi
#define FF_MIN_MS        80       // bundan kisa "dusus"ler sayilmaz (~3 cm)

// ---------------- ORTAM SINIRLARI -------------------------------------
#define TEMP_MIN_C     0.0f
#define TEMP_MAX_C     40.0f
#define HUM_MAX        85.0f

// ---------------- PUAN (100'den dusulen ceza puanlari) ----------------
#define PEN_DEVRILME   4
#define PEN_BILINMEYEN 3
#define PEN_TERS       5
#define PEN_KUTU_ACILDI 10   // yolda acilip tekrar kapatilirsa
#define PEN_ORTAM      5
// dusme:    5..35 arasi, yukseklige gore (4 + 0.25 * cm)
// firlatma: 15 + darbe siddeti (g), en cok 25

// ---------------- KAYIT ------------------------------------------------
#define EVENTS_SOFT_LIMIT  300000   // bayt; asilinca yalnizca onemli olaylar yazilir
#define EVENTS_HARD_LIMIT  450000
#define ORTAM_LOG_PERIOD_MS 600000  // 10 dakikada bir sicaklik/nem kaydi
