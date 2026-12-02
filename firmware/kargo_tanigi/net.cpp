// Ag katmani:
//  - Cihazin kendi WiFi agi (AP) + tum adresleri cihaza yonlendiren DNS (captive portal)
//  - Bilinen bir ag gorulunce istemci olarak baglanma (STA)
//  - MQTT ile olay kuyrugunu sunucuya aktarma. Sunucu her olayi veritabanina yazdiktan
//    sonra kargo/<cihaz>/ack konusuna sira numarasini gonderir; imlec ancak o zaman
//    ilerler. Baglanti koparsa onaylanmamis olaylar bastan gonderilir, sunucu
//    tekrarlari sira numarasindan ayiklar -> kayipsiz ve tekrarsiz aktarim.
#include "net.h"
#include "config.h"
#include "types.h"
#include "store.h"
#include <WiFi.h>
#include <DNSServer.h>
#include <PubSubClient.h>
#include <time.h>

static WiFiClient wcli;
static PubSubClient mqtt(wcli);
static DNSServer dns;
static char apSsid[32], tEv[48], tAck[48], tSt[48];
static bool apOn = false;
static uint32_t apOffAt = 0;

// --- STA durumu ---
static bool staWas = false, scanning = false, connecting = false, ntpSet = false;
static uint32_t tNextScan = 5000, tConn = 0;

// --- aktarim durumu ---
#define MAX_INFLIGHT 6
struct Fl { uint32_t seq; };
static Fl fl[MAX_INFLIGHT];
static int nFl = 0;
static size_t readPos = 0;
static uint32_t syncGen = 0xFFFFFFFF, tProgress = 0, tMqttTry = 0, tStatus = 0;

static bool due(uint32_t t) { return (int32_t)(millis() - t) >= 0; }

static void apStart() {
  if (apOn) return;
  WiFi.softAP(apSsid, strlen(AP_PASS) >= 8 ? AP_PASS : nullptr);
  delay(100);
  dns.start(53, "*", WiFi.softAPIP());
  apOn = true;
}

static void apStop() {
  if (!apOn) return;
  dns.stop();
  WiFi.softAPdisconnect(true);
  apOn = false;
}

void netApRequest() {
  apStart();
  apOffAt = millis() + (uint32_t)AP_ON_MINUTES * 60000UL;
}

bool netStaConnected() { return WiFi.status() == WL_CONNECTED; }
bool netMqttConnected() { return mqtt.connected(); }
bool netApOn() { return apOn; }
const char* netApSsid() { return apSsid; }

static void syncReset() { nFl = 0; readPos = 0; syncGen = storeGeneration(); tProgress = millis(); }

static void onMqtt(char* topic, byte* payload, unsigned int len) {
  char buf[48];
  if (len >= sizeof(buf)) return;
  memcpy(buf, payload, len);
  buf[len] = 0;
  const char* p = strstr(buf, "\"seq\":");
  if (!p) return;
  uint32_t seq = strtoul(p + 6, nullptr, 10);
  int keep = 0;
  for (int i = 0; i < nFl; i++) {
    if (fl[i].seq > seq) fl[keep++] = fl[i];
  }
  if (keep != nFl) tProgress = millis();
  nFl = keep;
  storeSetAcked(seq, nFl == 0);
}

void netBegin() {
  uint8_t mac[6];
  WiFi.persistent(false);
  WiFi.mode(WIFI_AP_STA);
  WiFi.setAutoReconnect(false);
  { uint64_t m = ESP.getEfuseMac(); memcpy(mac, &m, 6); }   // WiFi baslamadan da gecerli
  snprintf(app.devId, sizeof(app.devId), "kt-%02x%02x", mac[4], mac[5]);
  snprintf(apSsid, sizeof(apSsid), AP_SSID_PREFIX "%02X%02X", mac[4], mac[5]);
  snprintf(tEv, sizeof(tEv), "kargo/%s/olay", app.devId);
  snprintf(tAck, sizeof(tAck), "kargo/%s/ack", app.devId);
  snprintf(tSt, sizeof(tSt), "kargo/%s/durum", app.devId);
  if (AP_ALWAYS_ON) apStart();
  else WiFi.softAPdisconnect(true);
  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setBufferSize(768);
  mqtt.setKeepAlive(30);
  mqtt.setSocketTimeout(3);
  mqtt.setCallback(onMqtt);
}

static void staLoop() {
  if (WiFi.status() == WL_CONNECTED) {
    if (!staWas) {
      staWas = true;
      connecting = false;
      Serial.printf("[wifi] baglandi: %s  IP %s\n", WiFi.SSID().c_str(), WiFi.localIP().toString().c_str());
      configTime(3 * 3600, 0, "pool.ntp.org", "time.google.com");   // Turkiye UTC+3
    }
    if (!ntpSet) {
      time_t now = time(nullptr);
      if (now > 1700000000) { setEpoch((uint32_t)now); ntpSet = true; }
    }
    return;
  }
  if (staWas) { staWas = false; tNextScan = millis() + 3000; }
  if (connecting) {
    if (millis() - tConn > 12000) {
      WiFi.disconnect();
      connecting = false;
      tNextScan = millis() + WIFI_SCAN_PERIOD_MS;
    }
    return;
  }
  if (scanning) {
    int n = WiFi.scanComplete();
    if (n == WIFI_SCAN_RUNNING) return;
    scanning = false;
    tNextScan = millis() + WIFI_SCAN_PERIOD_MS;
    Serial.printf("[wifi] tarama: %d ag", n);
    for (int i = 0; i < n; i++) Serial.printf("  '%s'(%d)", WiFi.SSID(i).c_str(), (int)WiFi.RSSI(i));
    Serial.println();
    for (int i = 0; i < n && !connecting; i++) {
      for (size_t k = 0; k < sizeof(KNOWN_NETS) / sizeof(KNOWN_NETS[0]); k++) {
        if (WiFi.SSID(i) == KNOWN_NETS[k].ssid) {
          Serial.printf("[wifi] bilinen ag bulundu: %s\n", KNOWN_NETS[k].ssid);
          WiFi.begin(KNOWN_NETS[k].ssid, KNOWN_NETS[k].pass);
          connecting = true;
          tConn = millis();
          break;
        }
      }
    }
    WiFi.scanDelete();
    return;
  }
  // Tarama AP'yi kisa sureligine aksatir; AP'ye bagli telefon varken tarama yapma
  if (due(tNextScan) && WiFi.softAPgetStationNum() == 0) {
    WiFi.scanNetworks(true);
    scanning = true;
  }
}

static void publishStatus() {
  static char buf[420];
  appStatusJson(buf, sizeof(buf));
  mqtt.publish(tSt, buf, true);
  tStatus = millis();
}

static void syncPump() {
  if (syncGen != storeGeneration()) syncReset();
  if (nFl > 0 && millis() - tProgress > 6000) {   // onay gelmedi: onaylanmamislari bastan gonder
    nFl = 0;
    readPos = 0;
    tProgress = millis();
  }
  if (storeAcked() >= storeLastSeq()) return;
  static char line[320];
  int sent = 0, scanned = 0;
  // Dongu basina en cok 2 olay gonder, 40 satir tara: ana dongu bloklanmasin
  while (nFl < MAX_INFLIGHT && sent < 2 && scanned < 40) {
    size_t pos = readPos;
    if (!storeReadLine(pos, line, sizeof(line))) return;
    scanned++;
    const char* p = strstr(line, "\"seq\":");
    uint32_t seq = p ? strtoul(p + 6, nullptr, 10) : 0;
    if (seq <= storeAcked()) { readPos = pos; continue; }   // zaten onaylanmis
    if (!mqtt.publish(tEv, line)) return;
    readPos = pos;
    if (nFl == 0) tProgress = millis();
    fl[nFl++].seq = seq;
    sent++;
  }
}

static void mqttLoop() {
  if (WiFi.status() != WL_CONNECTED) return;
  if (!mqtt.connected()) {
    if (millis() - tMqttTry < 5000) return;
    tMqttTry = millis();
    wcli.stop();
    if (!wcli.connect(MQTT_HOST, MQTT_PORT, 2000)) { Serial.println("[mqtt] sunucuya ulasilamadi"); return; }
    const char* u = strlen(MQTT_USER) ? MQTT_USER : nullptr;
    const char* pw = strlen(MQTT_USER) ? MQTT_PASS : nullptr;
    char will[64];
    snprintf(will, sizeof(will), "{\"online\":false,\"boot\":%lu}", (unsigned long)app.boot);
    if (!mqtt.connect(app.devId, u, pw, tSt, 0, true, will)) { wcli.stop(); return; }
    Serial.println("[mqtt] baglandi");
    mqtt.subscribe(tAck, 1);
    syncReset();
    publishStatus();
  }
  mqtt.loop();
  if (millis() - tStatus > 10000) publishStatus();
  syncPump();
}

void netLoop() {
  if (apOn) dns.processNextRequest();
  if (!AP_ALWAYS_ON && apOn && due(apOffAt) && WiFi.softAPgetStationNum() == 0) apStop();
  staLoop();
  mqttLoop();
}
