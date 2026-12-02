#pragma once
#include <Arduino.h>

#define FS_HZ  100          // ornekleme hizi
#define WIN_N  200          // 2 saniyelik pencere

enum Cls : uint8_t {
  C_DURAGAN, C_ELDE, C_ARAC,          // surekli (tasima) siniflari
  C_DUSME, C_FIRLATMA, C_DEVRILME,    // anlik olay siniflari
  C_BILINMEYEN, C_YOK, C_COUNT
};
const char* clsName(Cls c);
Cls clsFromName(const char* s);
inline bool clsIsImpulse(Cls c) { return c == C_DUSME || c == C_FIRLATMA || c == C_DEVRILME; }
inline bool clsIsCont(Cls c)    { return c <= C_ARAC; }

enum Mode : uint8_t { MODE_RUN, MODE_REC_CONT, MODE_REC_TRIG };

// Olcum gorevinden ana donguye giden 2 saniyelik pencere
struct WindowJob {
  uint8_t  kind;          // 0 = surekli pencere, 1 = olay etrafina ortalanmis pencere
  uint32_t firstSample;   // pencerenin ilk orneginin sira numarasi
  uint32_t centerMs;      // olay ani (millis)
  int16_t  d[WIN_N][6];   // ham ax,ay,az,gx,gy,gz
  // yalnizca tetikli pencerede dolu:
  float    peakG;         // en buyuk ivme (g)
  float    peakGyro;      // en buyuk donus hizi (derece/sn)
  uint16_t ffMs;          // serbest dusus suresi (ms)
  float    preG;          // dususten hemen onceki en buyuk ivme (firlatma izi)
  float    ffGyro;        // havadayken ortalama donus hizi
};

struct Feat {
  float meanA[3];   // ortalama ivme vektoru (g)
  float meanMag;    // ortalama |a|
  float stdMag;     // |a| standart sapmasi
  float gstd;       // jiroskop standart sapmasi (derece/sn)
  float zcHz;       // |a| sinyalinin yaklasik baskin frekansi
  float tiltDeg;    // pencere basi ile sonu arasinda yercekimi yonu farki
};

struct Pred { Cls cls; float conf; float anom; };

struct AppState {
  char     devId[16];
  char     trip[8];
  uint32_t boot;
  float    penSum;
  Cls      durum;
  const char* yon;
  float    temp, hum;
  bool     dhtOk;
  bool     isik;        // kutu icine isik giriyor mu
  int      isikRaw;
  char     sonOlay[40];
  volatile uint8_t mode;
  char     recLabel[20];
  uint32_t recCount;
  char     evalGt[16];
  uint32_t evalCount;
  bool     imuOk;
  bool     aiOn;
};
extern AppState app;

uint32_t nowEpoch();                 // saat bilinmiyorsa 0
void     setEpoch(uint32_t epoch);
int      appStatusJson(char* buf, size_t n);
void     appNewTrip();
