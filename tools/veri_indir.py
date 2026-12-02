#!/usr/bin/env python3
"""Cihazdaki ham kayitlari indirir ve Edge Impulse'in kabul ettigi CSV'lere cevirir.

Kullanim (bilgisayar cihazin "KargoTanigi-XXXX" WiFi agina bagliyken):
  python tools/veri_indir.py                 # indir, CSV'ye cevir (veri/egitim/...)
  python tools/veri_indir.py --sil           # basariyla indirilenleri cihazdan sil (yer acmak icin)
  python tools/veri_indir.py --klasor veri/test   # test gunu verisini ayri klasore al

Cikti dosya adi:  <etiket>.<oturum>_<no>.csv   (Edge Impulse etiketi ilk noktadan onceki kisimdan alir)
Sutunlar: timestamp (ms), accX, accY, accZ (g), gyrX, gyrY, gyrZ (derece/sn / 100)

DIKKAT: Birimler cihazdaki classifier.cpp ile AYNI olmalidir. Birini degistirirseniz digerini de degistirin.
Yalnizca Python standart kutuphanesini kullanir.
"""
import argparse
import json
import struct
import time
import urllib.request
from pathlib import Path

ACC_LSB_PER_G = 2048.0
GYR_LSB_PER_DPS = 16.4
GYR_OLCEK = 100.0
N, EKSEN = 200, 6
BASLIK = struct.Struct("<IIB3x")              # sihirli sayi, ilk ornek no, tur
KAYIT = BASLIK.size + N * EKSEN * 2
SIHIR = 0x3157544B                            # "KTW1"

p = argparse.ArgumentParser()
p.add_argument("--cihaz", default="http://192.168.4.1")
p.add_argument("--klasor", default="veri/egitim")
p.add_argument("--sil", action="store_true")
a = p.parse_args()


def getir(yol: str, yontem: str = "GET") -> bytes:
    istek = urllib.request.Request(a.cihaz + yol, method=yontem)
    with urllib.request.urlopen(istek, timeout=60) as r:
        return r.read()


def csv_yaz(yol: Path, ornekler: list):
    with open(yol, "w") as f:
        f.write("timestamp,accX,accY,accZ,gyrX,gyrY,gyrZ\n")
        for i, s in enumerate(ornekler):
            ivme = [v / ACC_LSB_PER_G for v in s[:3]]
            donus = [v / GYR_LSB_PER_DPS / GYR_OLCEK for v in s[3:]]
            f.write(f"{i * 10}," + ",".join(f"{v:.4f}" for v in ivme + donus) + "\n")


hedef = Path(a.klasor)
hedef.mkdir(parents=True, exist_ok=True)
oturum = time.strftime("%m%d_%H%M")
liste = json.loads(getir("/api/rec/list"))["dosyalar"]
if not liste:
    print("Cihazda kayıt yok.")
toplam = {}
for d in liste:
    ad = d["ad"]
    etiket = ad.rsplit(".", 1)[0]
    ham = getir(f"/api/rec/get?f={ad}")
    if len(ham) != d["bayt"] or len(ham) % KAYIT:
        print(f"! {ad}: eksik indirildi ({len(ham)}/{d['bayt']} bayt), atlanıyor")
        continue
    pencereler = []
    for k in range(0, len(ham), KAYIT):
        sihir, ilk, tur = BASLIK.unpack_from(ham, k)
        if sihir != SIHIR:
            print(f"! {ad}: bozuk kayıt, atlanıyor")
            continue
        degerler = struct.unpack_from(f"<{N * EKSEN}h", ham, k + BASLIK.size)
        pencereler.append((ilk, tur, [degerler[i * EKSEN:(i + 1) * EKSEN] for i in range(N)]))

    sayac = 0
    # Olay pencereleri: her biri ayri 2 sn'lik ornek
    for ilk, tur, ornekler in pencereler:
        if tur == 1:
            sayac += 1
            csv_yaz(hedef / f"{etiket}.{oturum}_{sayac:03d}.csv", ornekler)
    # Surekli pencereler: ardisik olanlar tek uzun kayitta birlestirilir
    parca, beklenen = [], None
    surekli = [(i, o) for i, t, o in pencereler if t == 0] + [(None, None)]
    for ilk, ornekler in surekli:
        if ilk is None or (beklenen is not None and ilk != beklenen):
            if parca:
                sayac += 1
                csv_yaz(hedef / f"{etiket}.{oturum}_s{sayac:03d}.csv", parca)
            parca = []
        if ilk is not None:
            parca += ornekler
            beklenen = ilk + N
    toplam[etiket] = (len(pencereler), sayac)
    if a.sil:
        getir(f"/api/rec/del?f={ad}", "POST")

for etiket, (pencere, dosya) in sorted(toplam.items()):
    print(f"{etiket:12s} {pencere:4d} pencere ({pencere * 2} sn) -> {dosya} CSV")
print(f"Kayıt yeri: {hedef.resolve()}")
print("Edge Impulse'a yükleme:  edge-impulse-uploader --category split " + str(hedef / "*.csv"))
