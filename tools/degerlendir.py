#!/usr/bin/env python3
"""Test kaydindan (eval.csv) sinif basina F1 ve karisiklik matrisi cikarir;
yapay zeka modeli ile klasik esik tabanli yontemi AYNI veride kiyaslar.

  python tools/degerlendir.py eval.csv
  python tools/degerlendir.py --indir          # dosyayi cihazdan (192.168.4.1) indirip degerlendir
  python tools/degerlendir.py eval.csv --png   # matrisleri resim olarak da kaydet (matplotlib gerekir)

eval.csv sutunlari: tur, gercek, yz, yz_guven, anomali, kural, tepe_g, dusus_ms
Yalnizca Python standart kutuphanesini kullanir (--png haric).
"""
import argparse
import csv
import io
import urllib.request

SINIFLAR = ["duragan", "elde", "arac", "dusme", "firlatma", "devrilme", "bilinmeyen"]

p = argparse.ArgumentParser()
p.add_argument("dosya", nargs="?", default="eval.csv")
p.add_argument("--indir", action="store_true")
p.add_argument("--cihaz", default="http://192.168.4.1")
p.add_argument("--png", action="store_true")
a = p.parse_args()

if a.indir:
    veri = urllib.request.urlopen(a.cihaz + "/eval.csv", timeout=30).read().decode()
    open(a.dosya, "w").write(veri)
else:
    veri = open(a.dosya).read()
satirlar = list(csv.DictReader(io.StringIO(veri)))
if not satirlar:
    raise SystemExit("Test kaydı boş.")


def normal(tahmin: str) -> str:
    # "yok" = yontem karar vermedi; hicbir sinifa uymadigi icin "bilinmeyen" sayilir
    return tahmin if tahmin in SINIFLAR else "bilinmeyen"


def degerlendir(sutun: str):
    etiketler = [s for s in SINIFLAR if any(r["gercek"] == s or normal(r[sutun]) == s for r in satirlar)]
    m = {g: {t: 0 for t in etiketler} for g in etiketler}
    for r in satirlar:
        if r["gercek"] in m:
            m[r["gercek"]][normal(r[sutun])] += 1
    sonuc = {}
    for s in etiketler:
        tp = m[s][s]
        fp = sum(m[g][s] for g in etiketler if g != s)
        fn = sum(m[s][t] for t in etiketler if t != s)
        kesinlik = tp / (tp + fp) if tp + fp else 0.0
        duyarlilik = tp / (tp + fn) if tp + fn else 0.0
        f1 = 2 * kesinlik * duyarlilik / (kesinlik + duyarlilik) if kesinlik + duyarlilik else 0.0
        sonuc[s] = (kesinlik, duyarlilik, f1, tp + fn)
    dogru = sum(m[s][s] for s in etiketler)
    return etiketler, m, sonuc, dogru / len(satirlar)


def yazdir(baslik: str, sutun: str):
    etiketler, m, sonuc, dogruluk = degerlendir(sutun)
    print(f"\n=== {baslik} ===")
    print(f"{'sınıf':12s} {'kesinlik':>9s} {'duyarlılık':>11s} {'F1':>6s} {'örnek':>6s}")
    for s in etiketler:
        k, d, f, n = sonuc[s]
        print(f"{s:12s} {k:9.2f} {d:11.2f} {f:6.2f} {n:6d}")
    gercekler = [s for s in etiketler if sonuc[s][3] > 0]
    makro = sum(sonuc[s][2] for s in gercekler) / len(gercekler)
    print(f"doğruluk: {dogruluk:.2f}   makro F1: {makro:.2f}   (toplam {len(satirlar)} pencere)")
    print("\nKarışıklık matrisi (satır = gerçek, sütun = tahmin)")
    print(" " * 12 + "".join(f"{t[:8]:>9s}" for t in etiketler))
    for g in etiketler:
        print(f"{g:12s}" + "".join(f"{m[g][t]:9d}" for t in etiketler))
    return etiketler, m, makro


yz_var = any(r["yz"] not in ("yok", "") for r in satirlar)
sonuclar = []
if yz_var:
    sonuclar.append(("Yapay zekâ (Edge Impulse)", *yazdir("YAPAY ZEKÂ (Edge Impulse)", "yz")))
else:
    print("Not: kayıtta yapay zekâ tahmini yok (cihazda model yüklü değilken test yapılmış).")
sonuclar.append(("Eşik tabanlı yöntem", *yazdir("KLASİK EŞİK TABANLI YÖNTEM", "kural")))
if len(sonuclar) == 2:
    print(f"\nMakro F1 karşılaştırması: yapay zekâ {sonuclar[0][3]:.2f}  /  eşik tabanlı {sonuclar[1][3]:.2f}")

if a.png:
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    fig, eksenler = plt.subplots(1, len(sonuclar), figsize=(6.5 * len(sonuclar), 5.5), squeeze=False)
    for ax, (ad, etiketler, m, makro) in zip(eksenler[0], sonuclar):
        z = [[m[g][t] for t in etiketler] for g in etiketler]
        ust = max(max(r) for r in z) or 1
        ax.imshow(z, cmap="Blues", vmin=0, vmax=ust)
        ax.set_xticks(range(len(etiketler)), etiketler, rotation=45, ha="right")
        ax.set_yticks(range(len(etiketler)), etiketler)
        for i, r in enumerate(z):
            for k, v in enumerate(r):
                ax.text(k, i, v, ha="center", va="center", color="white" if v > ust / 2 else "#1c2430")
        ax.set_xlabel("Tahmin")
        ax.set_ylabel("Gerçek")
        ax.set_title(f"{ad} (makro F1 {makro:.2f})")
    fig.tight_layout()
    fig.savefig("karisiklik_matrisi.png", dpi=160)
    print("karisiklik_matrisi.png kaydedildi")
