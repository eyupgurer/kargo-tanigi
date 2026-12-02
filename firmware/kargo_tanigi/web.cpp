// Cihazin kendi web sunucusu: yerel yolculuk raporu + veri toplama + test arayuzu.
// Telefon cihazin WiFi agina baglaninca sayfa kendiliginden acilir (captive portal);
// acilmazsa tarayiciya 192.168.4.1 yazilir. Internet gerekmez.
#include "web.h"
#include "config.h"
#include "types.h"
#include "store.h"
#include "sense.h"
#include "web_page.h"
#include <WiFi.h>
#include <WebServer.h>
#include <LittleFS.h>

static WebServer server(80);

static void sendJson(const char* s) { server.send(200, "application/json", s); }

static bool safeName(const String& s) {
  if (s.length() == 0 || s.length() > 24) return false;
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (!(isalnum((unsigned char)c) || c == '_' || c == '.')) return false;
  }
  return s.indexOf("..") < 0;
}

static void hStatus() {
  static char buf[420];
  appStatusJson(buf, sizeof(buf));
  sendJson(buf);
}

static void hEvents() {
  File f = LittleFS.open(EVENTS_PATH, "r");
  if (!f) { server.send(200, "text/plain", ""); return; }
  server.streamFile(f, "text/plain");
  f.close();
}

static void hTime() {
  uint32_t e = strtoul(server.arg("e").c_str(), nullptr, 10);
  if (e > 1700000000UL && nowEpoch() == 0) setEpoch(e);   // saati telefondan al
  sendJson("{\"ok\":true}");
}

static void hTripNew() {
  appNewTrip();
  sendJson("{\"ok\":true}");
}

static void hRecStart() {
  String label = server.arg("label");
  if (!safeName(label) || label.indexOf('.') >= 0) { server.send(400, "text/plain", "gecersiz etiket"); return; }
  strlcpy(app.recLabel, label.c_str(), sizeof(app.recLabel));
  app.recCount = 0;
  app.evalGt[0] = 0;
  app.mode = (server.arg("tur") == "olay") ? MODE_REC_TRIG : MODE_REC_CONT;
  sendJson("{\"ok\":true}");
}

static void hRecStop() {
  app.mode = MODE_RUN;
  sendJson("{\"ok\":true}");
}

static void hRecList() {
  String out = "{\"bos\":";
  out += String((unsigned long)(LittleFS.totalBytes() - LittleFS.usedBytes()));
  out += ",\"dosyalar\":[";
  File dir = LittleFS.open(REC_DIR);
  bool first = true;
  if (dir) {
    for (File f = dir.openNextFile(); f; f = dir.openNextFile()) {
      if (!first) out += ",";
      first = false;
      String name = f.name();
      int slash = name.lastIndexOf('/');
      if (slash >= 0) name = name.substring(slash + 1);
      out += "{\"ad\":\"" + name + "\",\"bayt\":" + String((unsigned long)f.size()) +
             ",\"pencere\":" + String((unsigned long)(f.size() / (12 + sizeof(((WindowJob*)0)->d)))) + "}";
    }
  }
  out += "]}";
  sendJson(out.c_str());
}

static void hRecGet() {
  String name = server.arg("f");
  if (!safeName(name)) { server.send(400, "text/plain", "gecersiz ad"); return; }
  File f = LittleFS.open(String(REC_DIR "/") + name, "r");
  if (!f) { server.send(404, "text/plain", "yok"); return; }
  server.streamFile(f, "application/octet-stream");
  f.close();
}

static void hRecDel() {
  String name = server.arg("f");
  if (!safeName(name)) { server.send(400, "text/plain", "gecersiz ad"); return; }
  if (app.mode != MODE_RUN) { server.send(409, "text/plain", "once kaydi durdurun"); return; }
  LittleFS.remove(String(REC_DIR "/") + name);
  sendJson("{\"ok\":true}");
}

static void hEvalSet() {
  String gt = server.arg("gt");
  if (gt.length() && (!safeName(gt) || gt.indexOf('.') >= 0)) { server.send(400, "text/plain", "gecersiz etiket"); return; }
  if (app.mode != MODE_RUN) { server.send(409, "text/plain", "once kaydi durdurun"); return; }
  strlcpy(app.evalGt, gt.c_str(), sizeof(app.evalGt));
  sendJson("{\"ok\":true}");
}

static void hEvalGet() {
  File f = LittleFS.open(EVAL_PATH, "r");
  if (!f) { server.send(200, "text/csv", ""); return; }
  server.streamFile(f, "text/csv");
  f.close();
}

static void hEvalClear() {
  LittleFS.remove(EVAL_PATH);
  app.evalCount = 0;
  sendJson("{\"ok\":true}");
}

static void hNotFound() {
  // Captive portal: telefonun "internet var mi" yoklamalarini rapor sayfasina yonlendir
  server.sendHeader("Location", String("http://") + WiFi.softAPIP().toString() + "/", true);
  server.send(302, "text/plain", "");
}

void webBegin() {
  server.on("/", HTTP_GET, []() { server.send_P(200, "text/html; charset=utf-8", PAGE_HTML); });
  server.on("/api/status", HTTP_GET, hStatus);
  server.on("/api/events", HTTP_GET, hEvents);
  server.on("/api/time", HTTP_ANY, hTime);
  server.on("/api/trip/new", HTTP_POST, hTripNew);
  server.on("/api/rec/start", HTTP_POST, hRecStart);
  server.on("/api/rec/stop", HTTP_POST, hRecStop);
  server.on("/api/rec/list", HTTP_GET, hRecList);
  server.on("/api/rec/get", HTTP_GET, hRecGet);
  server.on("/api/rec/del", HTTP_POST, hRecDel);
  server.on("/api/eval/set", HTTP_POST, hEvalSet);
  server.on("/api/eval/clear", HTTP_POST, hEvalClear);
  server.on("/eval.csv", HTTP_GET, hEvalGet);
  server.onNotFound(hNotFound);
  server.begin();
}

void webLoop() { server.handleClient(); }
