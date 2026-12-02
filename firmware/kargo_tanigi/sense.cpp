// Olcum gorevi: 100 Hz ivme + donus verisini halka tampona yazar, iki tur pencere uretir:
//   1) Surekli pencere : her 1 sn'de bir, son 2 sn (duragan / elde / arac ayrimi icin)
//   2) Tetikli pencere : serbest dusus, darbe veya hizli donus gorulunce olayin TEPE
//                        noktasi pencerenin ortasina gelecek sekilde 2 sn (dusme /
//                        firlatma / devrilme icin). Egitim verisi de ayni kodla
//                        toplandigi icin modelin gordugu pencere ile birebir aynidir.
#include "sense.h"
#include "imu.h"
#include "config.h"

#define RING_N     512                 // 5.12 sn (2'nin kuvveti olmali)
#define RING_MASK  (RING_N - 1)
#define PRE_SEARCH   20                // tetikten 0.2 sn oncesi ..
#define POST_SEARCH  120               // .. 1.2 sn sonrasina kadar tepe aranir
#define POST_WAIT    (POST_SEARCH + WIN_N / 2)   // tepe sonrasi 1 sn'nin dolmasi icin
#define REFRACT_N    30

QueueHandle_t g_winQ = nullptr;
volatile uint32_t g_gaps = 0;

static int16_t  ring[RING_N][6];
static uint16_t ringA[RING_N];         // |a| mili-g
static uint16_t ringG[RING_N];         // |w| derece/sn x10
static uint32_t nSamp = 0;             // toplam ornek sayisi

enum { T_IDLE, T_CAPTURE, T_REFRACT };
static uint8_t  st = T_IDLE;
static uint32_t t0 = 0, lastCapEnd = 0, nextCont = WIN_N;
static int ffRun = 0, gyRun = 0;
static WindowJob job;                  // buyuk (2.4 KB): yiginda degil, statik

static void copyWindow(uint32_t ws) {
  for (int i = 0; i < WIN_N; i++) memcpy(job.d[i], ring[(ws + i) & RING_MASK], sizeof(job.d[0]));
  job.firstSample = ws;
}

static void emitCont() {
  job.kind = 0;
  copyWindow(nSamp - WIN_N);
  job.centerMs = millis();
  job.peakG = job.peakGyro = job.preG = job.ffGyro = 0;
  job.ffMs = 0;
  xQueueSend(g_winQ, &job, 0);         // kuyruk doluysa surekli pencere atlanabilir
}

static void emitTriggered() {
  uint32_t lo = t0 - PRE_SEARCH, hi = t0 + POST_SEARCH;
  // Tepe: once en buyuk ivme; belirgin darbe yoksa (devrilme) en buyuk donus hizi
  uint32_t pk = lo;
  for (uint32_t i = lo; i <= hi; i++) if (ringA[i & RING_MASK] > ringA[pk & RING_MASK]) pk = i;
  if (ringA[pk & RING_MASK] < 2000) {
    pk = lo;
    for (uint32_t i = lo; i <= hi; i++) if (ringG[i & RING_MASK] > ringG[pk & RING_MASK]) pk = i;
  }
  uint32_t ws = pk - WIN_N / 2;
  job.kind = 1;
  copyWindow(ws);
  job.centerMs = millis() - (nSamp - pk) * (1000 / FS_HZ);

  uint16_t pa = 0, pg = 0;
  for (uint32_t i = ws; i < ws + WIN_N; i++) {
    if (ringA[i & RING_MASK] > pa) pa = ringA[i & RING_MASK];
    if (ringG[i & RING_MASK] > pg) pg = ringG[i & RING_MASK];
  }
  job.peakG = pa / 1000.0f;
  job.peakGyro = pg / 10.0f;

  // Tepeden (carpma anindan) onceki en uzun serbest dusus kosusu
  const uint16_t ffThr = (uint16_t)(FF_MEAS_G * 1000);
  uint32_t oldest = nSamp - RING_N + 1;
  uint32_t s0 = (pk >= 150) ? pk - 150 : 0;
  if (nSamp >= RING_N && s0 < oldest) s0 = oldest;
  uint32_t bestLen = 0, bestStart = 0, runLen = 0, runStart = 0;
  for (uint32_t i = s0; i <= pk; i++) {
    if (ringA[i & RING_MASK] < ffThr) {
      if (runLen == 0) runStart = i;
      runLen++;
      if (runLen > bestLen) { bestLen = runLen; bestStart = runStart; }
    } else runLen = 0;
  }
  job.ffMs = bestLen * (1000 / FS_HZ);
  job.preG = 0;
  job.ffGyro = 0;
  if (bestLen > 0) {
    uint32_t p0 = (bestStart >= s0 + 40) ? bestStart - 40 : s0;
    uint16_t pre = 0;
    for (uint32_t i = p0; i < bestStart; i++) if (ringA[i & RING_MASK] > pre) pre = ringA[i & RING_MASK];
    job.preG = pre / 1000.0f;
    uint32_t sum = 0;
    for (uint32_t i = bestStart; i < bestStart + bestLen; i++) sum += ringG[i & RING_MASK];
    job.ffGyro = (sum / (float)bestLen) / 10.0f;
  }

  // Olay penceresi kaybolmamali: kuyruk doluysa en eski pencereyi at
  if (xQueueSend(g_winQ, &job, 0) != pdTRUE) {
    static WindowJob dump;
    xQueueReceive(g_winQ, &dump, 0);
    xQueueSend(g_winQ, &job, 0);
  }
}

static void processSample(const int16_t* s) {
  uint32_t i = nSamp;
  memcpy(ring[i & RING_MASK], s, sizeof(ring[0]));
  float ax = s[0], ay = s[1], az = s[2], gx = s[3], gy = s[4], gz = s[5];
  float a = sqrtf(ax * ax + ay * ay + az * az) / ACC_LSB_PER_G;
  float g = sqrtf(gx * gx + gy * gy + gz * gz) / GYR_LSB_PER_DPS;
  float am = a * 1000.0f, gm = g * 10.0f;
  ringA[i & RING_MASK] = am > 65535 ? 65535 : (uint16_t)am;
  ringG[i & RING_MASK] = gm > 65535 ? 65535 : (uint16_t)gm;
  nSamp++;

  uint8_t mode = app.mode;
  switch (st) {
    case T_IDLE:
      ffRun = (a < FF_TRIG_G) ? ffRun + 1 : 0;
      gyRun = (g > GYRO_TRIG_DPS) ? gyRun + 1 : 0;
      if (mode != MODE_REC_CONT && nSamp > 150 &&
          (ffRun >= 3 || a > IMPACT_TRIG_G || gyRun >= 5)) {
        st = T_CAPTURE;
        t0 = i;
      }
      break;
    case T_CAPTURE:
      if (nSamp >= t0 + POST_WAIT) {
        emitTriggered();
        st = T_REFRACT;
        lastCapEnd = nSamp;
      }
      break;
    case T_REFRACT:
      if (nSamp >= lastCapEnd + REFRACT_N) { st = T_IDLE; ffRun = gyRun = 0; }
      break;
  }

  if (nSamp >= nextCont) {
    // Veri toplarken pencereler ust uste binmesin diye 2 sn, calisirken 1 sn adim
    nextCont = nSamp + ((mode == MODE_REC_CONT) ? WIN_N : WIN_N / 2);
    // Olay penceresiyle cakisan surekli pencereler uretilmez
    if (mode != MODE_REC_TRIG && st == T_IDLE && nSamp - WIN_N >= lastCapEnd) emitCont();
  }
}

static void senseTask(void*) {
  static ImuSample buf[48];
  TickType_t last = xTaskGetTickCount();
  const bool fifo = imuFifoMode();
  for (;;) {
    int n = imuRead(buf, 48);
    if (n < 0) {
      // Ornek kaybi: pencereler sureksiz olmasin diye durumu sifirla
      g_gaps++;
      st = T_IDLE; ffRun = gyRun = 0;
      lastCapEnd = nSamp;
      nextCont = nSamp + WIN_N;
    } else {
      for (int i = 0; i < n; i++) processSample(buf[i].v);
    }
    vTaskDelayUntil(&last, pdMS_TO_TICKS(fifo ? 20 : 10));
  }
}

void senseBegin() {
  g_winQ = xQueueCreate(3, sizeof(WindowJob));
  xTaskCreatePinnedToCore(senseTask, "olcum", 4096, nullptr, 3, nullptr, 1);
}
