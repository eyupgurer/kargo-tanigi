// MPU6050 surucusu.
// Sensorun kendi FIFO tamponu kullanilir: ornekler sensorun icinde tam 100 Hz'de
// birikir, biz de 20 ms'de bir topluca okuruz. Boylece OLED guncellemesi veya WiFi
// yuzunden okuma gecikse bile ornek kaybolmaz ve ornekleme araligi bozulmaz.
#include "imu.h"
#include "config.h"
#include <Wire.h>

static uint8_t s_addr = MPU_ADDR;
static uint8_t s_who = 0;
static bool s_fifo = true;

static bool wr(uint8_t reg, uint8_t v) {
  Wire.beginTransmission(s_addr);
  Wire.write(reg);
  Wire.write(v);
  return Wire.endTransmission() == 0;
}

static int rd(uint8_t reg, uint8_t* buf, int n) {
  Wire.beginTransmission(s_addr);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return 0;
  int got = Wire.requestFrom((uint8_t)s_addr, (size_t)n, true);
  for (int i = 0; i < got; i++) buf[i] = Wire.read();
  return got;
}

static void fifoReset() {
  wr(0x6A, 0x04);   // USER_CTRL: FIFO sifirla
  wr(0x6A, 0x40);   // USER_CTRL: FIFO ac
}

static bool probe(uint8_t addr) {
  Wire.beginTransmission(addr);
  return Wire.endTransmission() == 0;
}

bool imuBegin() {
  if (!probe(s_addr)) {
    s_addr = (s_addr == 0x68) ? 0x69 : 0x68;
    if (!probe(s_addr)) return false;
  }
  wr(0x6B, 0x80);            // PWR_MGMT_1: reset
  delay(120);
  wr(0x6B, 0x01);            // uyku kapali, saat kaynagi: jiroskop X
  delay(20);
  rd(0x75, &s_who, 1);       // WHO_AM_I (0x68 = MPU6050; klonlarda 0x70/0x72/0x98 gorulebilir)
  wr(0x1A, 0x03);            // CONFIG: alcak geciren filtre ~44 Hz
  wr(0x19, 9);               // SMPLRT_DIV: 1 kHz / (1+9) = 100 Hz
  wr(0x1B, 0x18);            // jiroskop +-2000 derece/sn
  wr(0x1C, 0x18);            // ivmeolcer +-16 g
  if (s_who != 0x68) wr(0x1D, 0x03);  // MPU6500/9250 turevlerinde ivme filtresi ayri yazmacta
  wr(0x23, 0x78);            // FIFO_EN: ivme + 3 jiroskop ekseni (ornek basina 12 bayt)
  fifoReset();
  delay(100);
  uint8_t c[2] = {0, 0};
  rd(0x72, c, 2);
  s_fifo = (((uint16_t)c[0] << 8) | c[1]) >= 12;   // FIFO dolmuyorsa dogrudan okumaya gec
  if (!s_fifo) wr(0x6A, 0x00);
  return true;
}

uint8_t imuWhoAmI() { return s_who; }
bool imuFifoMode() { return s_fifo; }

static inline int16_t be16(const uint8_t* p) { return (int16_t)(((uint16_t)p[0] << 8) | p[1]); }

int imuRead(ImuSample* out, int maxN) {
  if (!s_fifo) {
    // Yedek yol: tek ornek oku (cagiran 10 ms'de bir cagirir)
    uint8_t b[14];
    if (rd(0x3B, b, 14) != 14) return 0;
    for (int k = 0; k < 3; k++) {
      out[0].v[k] = be16(b + 2 * k);
      out[0].v[3 + k] = be16(b + 8 + 2 * k);
    }
    return 1;
  }
  uint8_t c[2];
  if (rd(0x72, c, 2) != 2) return 0;
  uint16_t count = (((uint16_t)c[0] << 8) | c[1]) & 0x1FFF;
  if (count >= 500) {
    // Tasmaya yakin (MPU6500'de FIFO 512 bayt): hizayi kaybetmemek icin sifirla
    fifoReset();
    return -1;
  }
  int n = count / 12;
  if (n > maxN) n = maxN;
  int done = 0;
  while (done < n) {
    int chunk = n - done;
    if (chunk > 8) chunk = 8;            // Wire tamponu 128 bayt
    uint8_t b[96];
    if (rd(0x74, b, chunk * 12) != chunk * 12) break;
    for (int i = 0; i < chunk; i++) {
      const uint8_t* p = b + i * 12;
      for (int k = 0; k < 6; k++) out[done + i].v[k] = be16(p + 2 * k);
    }
    done += chunk;
  }
  return done;
}
