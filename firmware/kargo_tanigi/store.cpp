// Dahili flash (LittleFS) uzerinde olay kuyrugu.
// Her olay tek satir JSON olarak /ev.jsonl dosyasina eklenir; internet olmasa da
// kaybolmaz. Sunucu "aldim" dedikce (ack) aktarim imleci ilerler; dosya yolculuk
// boyunca silinmez, cunku teslimattaki yerel rapor da ayni dosyadan uretilir.
#include "store.h"
#include "config.h"
#include <LittleFS.h>
#include <Preferences.h>
#include <stdarg.h>

static Preferences prefs;
static uint32_t s_lastSeq = 0, s_acked = 0, s_gen = 0;

static uint32_t lineSeq(const char* line) {
  const char* p = strstr(line, "\"seq\":");
  return p ? strtoul(p + 6, nullptr, 10) : 0;
}

static float lineNum(const char* line, const char* key) {
  const char* p = strstr(line, key);
  return p ? strtof(p + strlen(key), nullptr) : 0;
}

static void newTripId() {
  snprintf(app.trip, sizeof(app.trip), "%04x", (unsigned)(esp_random() & 0xFFFF));
  prefs.putString("trip", app.trip);
}

void storeBegin() {
  if (!LittleFS.begin(true)) Serial.println("[kayit] LittleFS acilamadi!");
  LittleFS.mkdir(REC_DIR);
  prefs.begin("kt", false);
  app.boot = prefs.getUInt("boot", 0) + 1;
  prefs.putUInt("boot", app.boot);
  s_acked = prefs.getUInt("acked", 0);
  s_lastSeq = prefs.getUInt("seqbase", 0);
  String t = prefs.getString("trip", "");
  if (t.length() == 0) newTripId();
  else strlcpy(app.trip, t.c_str(), sizeof(app.trip));

  // Acilista dosyayi tara: son sira numarasi ve toplam ceza puani
  app.penSum = 0;
  size_t pos = 0;
  static char line[320];
  while (storeReadLine(pos, line, sizeof(line))) {
    uint32_t s = lineSeq(line);
    if (s > s_lastSeq) s_lastSeq = s;
    app.penSum += lineNum(line, "\"pen\":");
  }
  if (s_acked > s_lastSeq) s_acked = s_lastSeq;
}

bool storeReadLine(size_t& pos, char* buf, size_t n) {
  File f = LittleFS.open(EVENTS_PATH, "r");
  if (!f) return false;
  if (pos >= f.size() || !f.seek(pos)) { f.close(); return false; }
  size_t len = f.readBytesUntil('\n', buf, n - 1);
  buf[len] = 0;
  pos = f.position();
  f.close();
  return len > 0;
}

size_t storeEventsSize() {
  File f = LittleFS.open(EVENTS_PATH, "r");
  if (!f) return 0;
  size_t s = f.size();
  f.close();
  return s;
}

bool logEvent(bool important, const char* fmt, ...) {
  size_t sz = storeEventsSize();
  if (sz > EVENTS_HARD_LIMIT || (!important && sz > EVENTS_SOFT_LIMIT)) return false;
  static char body[220], line[320];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(body, sizeof(body), fmt, ap);
  va_end(ap);
  uint32_t seq = s_lastSeq + 1;
  int n = snprintf(line, sizeof(line), "{\"seq\":%lu,\"trip\":\"%s\",\"boot\":%lu,\"up\":%lu,\"t\":%lu,%s}\n",
                   (unsigned long)seq, app.trip, (unsigned long)app.boot, (unsigned long)millis(),
                   (unsigned long)nowEpoch(), body);
  if (n <= 0 || n >= (int)sizeof(line)) return false;
  File f = LittleFS.open(EVENTS_PATH, "a");
  if (!f) return false;
  size_t w = f.print(line);
  f.close();
  if (w != (size_t)n) return false;
  s_lastSeq = seq;
  app.penSum += lineNum(body, "\"pen\":");
  Serial.print("[olay] ");
  Serial.print(line);
  return true;
}

void storeNewTrip() {
  LittleFS.remove(EVENTS_PATH);
  LittleFS.remove(EVAL_PATH);
  prefs.putUInt("seqbase", s_lastSeq);   // sira numarasi yolculuklar arasinda da artmaya devam eder
  s_acked = s_lastSeq;                   // aktarilmamis eski olaylar birakilir
  prefs.putUInt("acked", s_acked);
  newTripId();
  app.penSum = 0;
  s_gen++;
}

uint32_t storeLastSeq() { return s_lastSeq; }
uint32_t storeAcked() { return s_acked; }
uint32_t storeGeneration() { return s_gen; }

void storeSetAcked(uint32_t seq, bool persist) {
  if (seq > s_acked && seq <= s_lastSeq) s_acked = seq;
  if (persist && prefs.getUInt("acked", 0) != s_acked) prefs.putUInt("acked", s_acked);
}

// ---- Ham veri kaydi: /rec/<etiket>.bin ; kayit = 12 bayt baslik + 200x6 int16 ----
bool recAppend(const char* label, const WindowJob& w) {
  if (LittleFS.totalBytes() - LittleFS.usedBytes() < 40000) return false;   // yer kalmadi
  char path[48];
  snprintf(path, sizeof(path), REC_DIR "/%s.bin", label);
  File f = LittleFS.open(path, "a");
  if (!f) return false;
  struct __attribute__((packed)) { uint32_t magic; uint32_t first; uint8_t kind; uint8_t pad[3]; } h =
      { 0x3157544B /* "KTW1" */, w.firstSample, w.kind, {0, 0, 0} };
  size_t n = f.write((const uint8_t*)&h, sizeof(h));
  n += f.write((const uint8_t*)w.d, sizeof(w.d));
  f.close();
  return n == sizeof(h) + sizeof(w.d);
}

void evalAppend(const WindowJob& w, const char* gt, Pred ai, Pred rule) {
  bool fresh = !LittleFS.exists(EVAL_PATH);
  File f = LittleFS.open(EVAL_PATH, "a");
  if (!f) return;
  if (fresh) f.print("tur,gercek,yz,yz_guven,anomali,kural,tepe_g,dusus_ms\n");
  f.printf("%s,%s,%s,%.2f,%.2f,%s,%.2f,%u\n", w.kind ? "olay" : "surekli", gt,
           clsName(ai.cls), ai.conf, ai.anom, clsName(rule.cls), w.peakG, (unsigned)w.ffMs);
  f.close();
}
