// =====================================================================
//  KARGO TANIGI - Yapay zeka ile paket tasima takibi (ESP32)
//
//  Gorev dagilimi:
//   - olcum gorevi (sense.cpp) : MPU6050'den 100 Hz veri, pencere uretimi
//   - ana dongu (bu dosya)     : siniflandirma, olay kaydi, puan, isik/DHT,
//                                WiFi/MQTT aktarimi, web arayuzu, ekran
//
//  Ayarlarin tamami config.h dosyasindadir.
// =====================================================================
#include <Wire.h>
#include "config.h"
#include "types.h"
#include "imu.h"
#include "sense.h"
#include "classifier.h"
#include "store.h"
#include "net.h"
#include "web.h"
#include "ui.h"

SET_LOOP_TASK_STACK_SIZE(16 * 1024);   // model calistirmak icin genis yigin

AppState app;
static WindowJob rx;                   // kuyruktan alinan pencere (2.4 KB, statik)
static int64_t epochOffsetMs = 0;      // epoch_ms - millis ; 0 = saat bilinmiyor

// ---------------- saat ------------------------------------------------
uint32_t nowEpoch() {
  if (epochOffsetMs == 0) return 0;
  return (uint32_t)((epochOffsetMs + (int64_t)millis()) / 1000);
}
void setEpoch(uint32_t epoch) { epochOffsetMs = (int64_t)epoch * 1000 - (int64_t)millis(); }

static int puan() {
  int p = 100 - (int)(app.penSum + 0.5f);
  return p < 0 ? 0 : p;
}

int appStatusJson(char* buf, size_t n) {
  char th[40];
  if (app.dhtOk) snprintf(th, sizeof(th), "\"T\":%.1f,\"H\":%.0f", app.temp, app.hum);
  else snprintf(th, sizeof(th), "\"T\":null,\"H\":null");
  return snprintf(buf, n,
    "{\"online\":true,\"dev\":\"%s\",\"trip\":\"%s\",\"boot\":%lu,\"up\":%lu,\"t\":%lu,"
    "\"puan\":%d,\"durum\":\"%s\",\"yon\":\"%s\",%s,\"isik\":%d,\"bekleyen\":%lu,\"son_seq\":%lu,"
    "\"mod\":\"%s\",\"etiket\":\"%s\",\"kayit_n\":%lu,\"gt\":\"%s\",\"test_n\":%lu,"
    "\"yz\":%d,\"kayip\":%lu,\"fw\":\"" FW_VERSION "\"}",
    app.devId, app.trip, (unsigned long)app.boot, (unsigned long)millis(), (unsigned long)nowEpoch(),
    puan(), clsName(app.durum), app.yon ? app.yon : "", th, app.isik ? 1 : 0,
    (unsigned long)(storeLastSeq() - storeAcked()), (unsigned long)storeLastSeq(),
    app.mode == MODE_RUN ? "calisma" : "kayit", app.recLabel, (unsigned long)app.recCount,
    app.evalGt, (unsigned long)app.evalCount, app.aiOn ? 1 : 0, (unsigned long)g_gaps);
}

// ---------------- durum / yon takibi ----------------------------------
static Cls candState = C_YOK;
static uint8_t candStateN = 0;
static const char* candYon = nullptr;
static uint8_t candYonN = 0;

static void resetTracking() {
  app.durum = C_YOK;
  app.yon = nullptr;
  candState = C_YOK;
  candStateN = candYonN = 0;
  candYon = nullptr;
}

void appNewTrip() {
  storeNewTrip();
  resetTracking();
  strlcpy(app.sonOlay, "yeni yolculuk", sizeof(app.sonOlay));
  logEvent(true, "\"k\":\"boot\",\"neden\":\"yeni_yolculuk\"");
}

// Tasima durumu ancak art arda 3 pencere ayni seyi soylerse degisir (titreme onlenir)
static void updateState(Pred p) {
  if (p.cls == C_YOK) return;
  if (p.cls == app.durum) { candStateN = 0; return; }
  if (p.cls == candState) candStateN++;
  else { candState = p.cls; candStateN = 1; }
  if (candStateN < 3) return;
  app.durum = p.cls;
  candStateN = 0;
  int pen = (p.cls == C_BILINMEYEN) ? PEN_BILINMEYEN : 0;
  logEvent(p.cls == C_BILINMEYEN, "\"k\":\"durum\",\"cls\":\"%s\",\"conf\":%.2f,\"anom\":%.2f,\"pen\":%d",
           clsName(p.cls), p.conf, p.anom, pen);
}

// Yercekimi vektorunden kutunun hangi yuzunun yukari baktigi
static const char* faceOf(const Feat& f) {
  int ax = 0;
  for (int k = 1; k < 3; k++) if (fabsf(f.meanA[k]) > fabsf(f.meanA[ax])) ax = k;
  if (fabsf(f.meanA[ax]) < 0.75f) return nullptr;         // egik: karar verme
  if (ax != UP_AXIS) return "yan";
  return (f.meanA[ax] * UP_SIGN > 0) ? "duz" : "ters";
}

static void updateOrientation(const Feat& f) {
  // Yalnizca sakin pencerelerde (olculen ivme ~ yercekimi) karar ver
  if (f.gstd > 40.0f || fabsf(f.meanMag - 1.0f) > 0.2f) return;
  const char* y = faceOf(f);
  if (!y) return;
  if (app.yon && strcmp(y, app.yon) == 0) { candYonN = 0; return; }
  if (candYon && strcmp(y, candYon) == 0) candYonN++;
  else { candYon = y; candYonN = 1; }
  if (candYonN < 2) return;
  bool ilk = (app.yon == nullptr);
  app.yon = y;
  candYonN = 0;
  int pen = (!ilk && strcmp(y, "ters") == 0) ? PEN_TERS : 0;
  logEvent(true, "\"k\":\"yon\",\"yon\":\"%s\",\"pen\":%d", y, pen);
}

// ---------------- pencere isleme --------------------------------------
static void handleWindow(const WindowJob& w) {
  if (app.mode != MODE_RUN) {
    // Veri toplama: pencereyi ham olarak diske yaz
    bool want = (app.mode == MODE_REC_TRIG) ? (w.kind == 1) : (w.kind == 0);
    if (want) {
      if (recAppend(app.recLabel, w)) app.recCount++;
      else app.mode = MODE_RUN;          // disk doldu
    }
    return;
  }

  Feat f;
  computeFeat(w, f);
  Pred rule = ruleClassify(w, f);
  Pred ai = app.aiOn ? aiClassify(w) : rule;

  if (app.evalGt[0]) {
    // Olay sinifi test edilirken yalnizca tetikli pencereler sayilir
    // (dusme denemesinin oncesi/sonrasi dogal olarak "elde" veya "duragan"dir)
    bool gtImpulse = clsIsImpulse(clsFromName(app.evalGt));
    if (w.kind == 1 || !gtImpulse) {
      evalAppend(w, app.evalGt, app.aiOn ? ai : Pred{ C_YOK, 0, 0 }, rule);
      app.evalCount++;
    }
  }

  if (w.kind == 0) {
    updateOrientation(f);
    updateState(ai);
    return;
  }

  // Tetikli pencere: yalnizca gercek bir olaysa kaydet
  Cls c = ai.cls;
  bool sert = (w.peakG >= 2.5f || w.ffMs >= FF_MIN_MS);
  if (!(clsIsImpulse(c) || (c == C_BILINMEYEN && sert))) return;

  float h = (c == C_DUSME && w.ffMs >= FF_MIN_MS) ? dropHeightCm(w.ffMs) : 0;
  float pen;
  if (c == C_DUSME) pen = constrain(4.0f + 0.25f * h, 5.0f, 35.0f);
  else if (c == C_FIRLATMA) pen = 15.0f + min(10.0f, w.peakG);
  else if (c == C_DEVRILME) pen = PEN_DEVRILME;
  else pen = PEN_BILINMEYEN;

  // Olay ani, kayit anindan ~1.2 sn oncedir: "up" alanini olay anina cekmek icin fark yazilir
  logEvent(true,
    "\"k\":\"olay\",\"cls\":\"%s\",\"conf\":%.2f,\"anom\":%.2f,\"kural\":\"%s\",\"g\":%.1f,\"ff\":%u,\"h\":%.0f,"
    "\"once\":%lu,\"pen\":%.0f",
    clsName(c), ai.conf, ai.anom, clsName(rule.cls), w.peakG, (unsigned)w.ffMs, h,
    (unsigned long)(millis() - w.centerMs), pen);
  if (c == C_DUSME) snprintf(app.sonOlay, sizeof(app.sonOlay), "DUSME %.0fcm %.1fg", h, w.peakG);
  else snprintf(app.sonOlay, sizeof(app.sonOlay), "%s %.1fg", clsName(c), w.peakG);
}

// ---------------- isik sensoru (kutu acildi mi) -----------------------
static void lightLoop() {
  static bool raw = false, stable = false, armed = false, acildi = false, init = false;
  static uint32_t tChange = 0, tDark = 0;
  bool v = digitalRead(PIN_LIGHT_DO) == (LIGHT_DO_ACTIVE_LOW ? LOW : HIGH);
  if (!init) { raw = stable = v; init = true; tChange = millis(); }
  if (v != raw) { raw = v; tChange = millis(); }
  if (raw != stable && millis() - tChange > 400) stable = raw;
  app.isik = stable;
  if (PIN_LIGHT_AO >= 0) {
    static uint32_t tA = 0;
    if (millis() - tA > 1000) { tA = millis(); app.isikRaw = analogRead(PIN_LIGHT_AO); }
  }

  if (!armed) {
    // Kutu ilk kez kapatilip 5 sn karanlik kalana kadar "acilma" sayilmaz (hazirlik asamasi)
    if (stable) { tDark = 0; return; }
    if (tDark == 0) tDark = millis();
    if (millis() - tDark > 5000) {
      armed = true;
      logEvent(true, "\"k\":\"isik\",\"acik\":0,\"pen\":0");
    }
    return;
  }
  static bool last = false;
  if (stable == last) return;
  last = stable;
  if (stable) {
    acildi = true;
    logEvent(true, "\"k\":\"isik\",\"acik\":1,\"pen\":0");
    strlcpy(app.sonOlay, "KUTU ACILDI", sizeof(app.sonOlay));
    if (!AP_ALWAYS_ON) netApRequest();   // teslimat: yerel rapor agini ac
  } else {
    // Acildiktan sonra tekrar kapandiysa bu teslimat degil, yolda acilmadir -> ceza
    logEvent(true, "\"k\":\"isik\",\"acik\":0,\"pen\":%d", acildi ? PEN_KUTU_ACILDI : 0);
    acildi = false;
  }
}


// DHT11'i dogrudan okur (DHTesp bu kartta surekli saglama hatasi verdi).
// Donus: true = gecerli olcum. Bit suresi: ~27 us = 0, ~75 us = 1.
static int s_dhtN = 0;
static bool dhtRead(float& T, float& H) {
  static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
  uint8_t b[5] = {0, 0, 0, 0, 0};
  bool ok = true;
  auto waitLvl = [](int lvl) -> int32_t {
    uint32_t t0 = micros();
    while (digitalRead(PIN_DHT) != lvl) if (micros() - t0 > 200) return -1;
    return micros() - t0;
  };
  static uint8_t hi[48];
  int n = 0;
  pinMode(PIN_DHT, OUTPUT);
  digitalWrite(PIN_DHT, LOW);
  delay(20);
  portENTER_CRITICAL(&mux);              // hat birakilmadan once: araya gorev girmesin
  pinMode(PIN_DHT, INPUT_PULLUP);
  // Hat birakildiktan sonraki tum "yuksek" darbeleri topla; son 40 tanesi veridir.
  // Boylece baslangictaki yanit darbesine hizalanma hatasi olcumu bozmaz.
  while (n < 48) {
    if (waitLvl(HIGH) < 0) break;
    int32_t h = waitLvl(LOW);
    if (h < 0) break;
    hi[n++] = (uint8_t)h;
  }
  portEXIT_CRITICAL(&mux);
  if (n < 40) ok = false;
  for (int i = 0; i < 40 && ok; i++) b[i / 8] = (b[i / 8] << 1) | (hi[n - 40 + i] > 48 ? 1 : 0);
  s_dhtN = n;
  if (!ok || (uint8_t)(b[0] + b[1] + b[2] + b[3]) != b[4] || (b[0] == 0 && b[2] == 0)) return false;
  H = b[0] + b[1] / 10.0f;
  T = (b[2] & 0x7F) + (b[3] & 0x0F) / 10.0f;
  if (b[2] & 0x80) T = -T;
  return true;
}

// ---------------- sicaklik / nem --------------------------------------
static void dhtLoop() {
  static uint32_t tRead = 0, tLog = 0;
  static bool uyari = false, ilk = true;
  if (millis() - tRead < 5000) return;
  tRead = millis();
  struct { float temperature, humidity; } v;
  static uint8_t hata = 0;
  bool okundu = dhtRead(v.temperature, v.humidity);
  Serial.printf("[sensor] dht=%s n=%d T=%.1f H=%.0f  isik DO=%d AO=%d\n", okundu ? "OK" : (s_dhtN < 40 ? "EKSIK" : "SAGLAMA"), s_dhtN, okundu ? v.temperature : 0.0f,
                okundu ? v.humidity : 0.0f, digitalRead(PIN_LIGHT_DO), analogRead(PIN_LIGHT_AO));
  if (!okundu) { if (++hata >= 3) app.dhtOk = false; return; }   // tek tuk hatada son degeri koru
  hata = 0;
  app.dhtOk = true;
  app.temp = v.temperature;
  app.hum = v.humidity;
  bool disinda = (v.temperature < TEMP_MIN_C || v.temperature > TEMP_MAX_C || v.humidity > HUM_MAX);
  if (disinda != uyari) {
    uyari = disinda;
    logEvent(true, "\"k\":\"ortam\",\"T\":%.1f,\"H\":%.0f,\"uyari\":%d,\"pen\":%d",
             v.temperature, v.humidity, uyari ? 1 : 0, uyari ? PEN_ORTAM : 0);
    tLog = millis();
  } else if (ilk || millis() - tLog > ORTAM_LOG_PERIOD_MS) {
    logEvent(false, "\"k\":\"ortam\",\"T\":%.1f,\"H\":%.0f,\"uyari\":%d,\"pen\":0", v.temperature, v.humidity, uyari ? 1 : 0);
    tLog = millis();
  }
  ilk = false;
}

// ---------------- tus: 3 sn basili tut = yeni yolculuk ------------------
static void buttonLoop() {
  static uint32_t tDown = 0;
  static bool done = false;
  if (digitalRead(PIN_BUTTON) == LOW) {
    if (tDown == 0) { tDown = millis(); done = false; }
    if (!done && millis() - tDown > 3000) { done = true; appNewTrip(); }
    if (!AP_ALWAYS_ON) netApRequest();
  } else tDown = 0;
}

static const char* resetReason() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON:  return "guc_verildi";
    case ESP_RST_BROWNOUT: return "voltaj_dustu";
    case ESP_RST_SW:       return "yazilim";
    case ESP_RST_PANIC:    return "hata";
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:      return "watchdog";
    default:               return "diger";
  }
}

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println("\n=== Kargo Tanigi " FW_VERSION " ===");
  pinMode(PIN_BUTTON, INPUT_PULLUP);
  pinMode(PIN_LIGHT_DO, INPUT);
  memset(&app, 0, sizeof(app));
  resetTracking();
  app.mode = MODE_RUN;
  app.aiOn = aiAvailable();

  Wire.begin(PIN_SDA, PIN_SCL, 400000);
  Serial.print("[i2c] bulunan adresler:");
  for (uint8_t a = 8; a < 120; a++) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) Serial.printf(" 0x%02X", a);
  }
  Serial.println();

  uiBegin();
  storeBegin();
  netBegin();
  webBegin();
  pinMode(PIN_DHT, INPUT_PULLUP);

  app.imuOk = imuBegin();
  Serial.printf("[imu] %s  WHO_AM_I=0x%02X  mod=%s\n", app.imuOk ? "tamam" : "BULUNAMADI",
                imuWhoAmI(), imuFifoMode() ? "FIFO" : "dogrudan");
  Serial.printf("[cihaz] kimlik=%s  ag=%s  yolculuk=%s  acilis=%lu  yz=%s\n", app.devId, netApSsid(),
                app.trip, (unsigned long)app.boot, app.aiOn ? "Edge Impulse" : "kural tabanli");

  // Yolculuk sirasinda guc kesilip geldiyse (sert darbe kabloyu oynatabilir) bu da bir kanittir
  logEvent(true, "\"k\":\"boot\",\"neden\":\"%s\"", resetReason());
  if (app.imuOk) senseBegin();
}

void loop() {
  if (g_winQ && xQueueReceive(g_winQ, &rx, 0) == pdTRUE) handleWindow(rx);
  lightLoop();
  dhtLoop();
  buttonLoop();
  netLoop();
  webLoop();
  uiLoop();
  delay(2);
}
