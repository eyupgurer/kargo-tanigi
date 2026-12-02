#include "classifier.h"
#include "config.h"

static const char* const NAMES[C_COUNT] = {
  "duragan", "elde", "arac", "dusme", "firlatma", "devrilme", "bilinmeyen", "yok"
};

const char* clsName(Cls c) { return c < C_COUNT ? NAMES[c] : "yok"; }

Cls clsFromName(const char* s) {
  for (int i = 0; i < C_COUNT; i++) if (strcmp(s, NAMES[i]) == 0) return (Cls)i;
  return C_YOK;
}

// Serbest dusus suresinden yukseklik: h = 1/2 g t^2
float dropHeightCm(uint16_t ffMs) {
  float t = ffMs / 1000.0f;
  return 0.5f * 981.0f * t * t;
}

void computeFeat(const WindowJob& w, Feat& f) {
  double sA[3] = {0, 0, 0}, sG[3] = {0, 0, 0}, sG2[3] = {0, 0, 0}, sM = 0, sM2 = 0;
  static float mag[WIN_N];
  float v1[3] = {0, 0, 0}, v2[3] = {0, 0, 0};
  for (int n = 0; n < WIN_N; n++) {
    float a[3], m2 = 0;
    for (int k = 0; k < 3; k++) {
      a[k] = w.d[n][k] / ACC_LSB_PER_G;
      sA[k] += a[k];
      m2 += a[k] * a[k];
      float g = w.d[n][3 + k] / GYR_LSB_PER_DPS;
      sG[k] += g;
      sG2[k] += g * g;
      if (n < 20) v1[k] += a[k];
      if (n >= WIN_N - 20) v2[k] += a[k];
    }
    mag[n] = sqrtf(m2);
    sM += mag[n];
    sM2 += m2;
  }
  for (int k = 0; k < 3; k++) f.meanA[k] = sA[k] / WIN_N;
  f.meanMag = sM / WIN_N;
  double var = sM2 / WIN_N - (double)f.meanMag * f.meanMag;
  f.stdMag = var > 0 ? sqrt(var) : 0;
  double gv = 0;
  for (int k = 0; k < 3; k++) {
    double m = sG[k] / WIN_N;
    gv += sG2[k] / WIN_N - m * m;      // sapma kullanildigi icin jiroskop ofseti etkilemez
  }
  f.gstd = gv > 0 ? sqrt(gv) : 0;

  int zc = 0;
  bool pos = mag[0] > f.meanMag;
  for (int n = 1; n < WIN_N; n++) {
    bool p = mag[n] > f.meanMag;
    if (p != pos) { zc++; pos = p; }
  }
  f.zcHz = zc / 2.0f / (WIN_N / (float)FS_HZ);

  float dot = 0, n1 = 0, n2 = 0;
  for (int k = 0; k < 3; k++) { dot += v1[k] * v2[k]; n1 += v1[k] * v1[k]; n2 += v2[k] * v2[k]; }
  float c = (n1 > 0 && n2 > 0) ? dot / sqrtf(n1 * n2) : 1;
  if (c > 1) c = 1;
  if (c < -1) c = -1;
  f.tiltDeg = acosf(c) * 57.29578f;
}

// ---------------------------------------------------------------------
// Klasik esik tabanli siniflandirici. Model yokken sistemi calistirir ve
// degerlendirmede yapay zeka ile ayni veride kiyaslanir.
// ---------------------------------------------------------------------
Pred ruleClassify(const WindowJob& w, const Feat& f) {
  Pred p = { C_YOK, 0.5f, 0 };
  if (w.kind == 1) {
    if (w.ffMs >= FF_MIN_MS) {
      p.cls = (w.preG >= 1.8f || w.ffGyro >= 250.0f) ? C_FIRLATMA : C_DUSME;
      p.conf = 0.8f;
    } else if (f.tiltDeg >= 50.0f && w.peakGyro >= 150.0f) {
      p.cls = C_DEVRILME;
      p.conf = 0.7f;
    } else if (w.peakG >= 3.0f) {
      p.cls = C_BILINMEYEN;            // dususuz sert darbe: tanimli siniflara uymuyor
      p.conf = 0.6f;
    }
    return p;
  }
  if (f.stdMag < 0.03f && f.gstd < 2.0f) { p.cls = C_DURAGAN; p.conf = 0.9f; }
  else if (f.gstd < 12.0f && f.zcHz >= 5.0f) { p.cls = C_ARAC; p.conf = 0.6f; }
  else { p.cls = C_ELDE; p.conf = 0.6f; }
  return p;
}

// ---------------------------------------------------------------------
// Edge Impulse (TinyML)
// Modele giden birimler: ivme = g, donus = derece/sn / 100
// (tools/veri_indir.py egitim verisini AYNI birimlerle yazar; birini
//  degistirirseniz digerini de degistirin.)
// ---------------------------------------------------------------------
#if USE_EDGE_IMPULSE
#include EI_HEADER

static_assert(EI_CLASSIFIER_RAW_SAMPLE_COUNT == WIN_N, "Edge Impulse pencere boyu 2000 ms / 100 Hz olmali");
static_assert(EI_CLASSIFIER_RAW_SAMPLES_PER_FRAME == 6, "Edge Impulse 6 eksenle egitilmeli");

static float s_feat[WIN_N * 6];

static int getData(size_t offset, size_t length, float* out) {
  memcpy(out, s_feat + offset, length * sizeof(float));
  return 0;
}

bool aiAvailable() { return true; }

Pred aiClassify(const WindowJob& w) {
  Pred p = { C_YOK, 0, 0 };
  for (int n = 0; n < WIN_N; n++) {
    for (int k = 0; k < 3; k++) {
      s_feat[n * 6 + k] = w.d[n][k] / ACC_LSB_PER_G;
      s_feat[n * 6 + 3 + k] = w.d[n][3 + k] / GYR_LSB_PER_DPS / 100.0f;
    }
  }
  signal_t sig;
  sig.total_length = WIN_N * 6;
  sig.get_data = &getData;
  ei_impulse_result_t res = { 0 };
  if (run_classifier(&sig, &res, false) != EI_IMPULSE_OK) return p;
  int best = 0;
  for (int i = 1; i < EI_CLASSIFIER_LABEL_COUNT; i++)
    if (res.classification[i].value > res.classification[best].value) best = i;
  p.cls = clsFromName(res.classification[best].label);
  p.conf = res.classification[best].value;
#if EI_CLASSIFIER_HAS_ANOMALY
  p.anom = res.anomaly;
  if (p.anom > AI_ANOM_THRESH) p.cls = C_BILINMEYEN;
#endif
  if (p.conf < AI_MIN_CONF || p.cls == C_YOK) p.cls = C_BILINMEYEN;
  return p;
}

#else

bool aiAvailable() { return false; }
Pred aiClassify(const WindowJob&) { Pred p = { C_YOK, 0, 0 }; return p; }

#endif
