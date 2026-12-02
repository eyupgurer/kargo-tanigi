"""Olay listesinden yolculuk ozeti ve tasima puani.

Ceza puanlarini cihaz hesaplar ve her olayin "pen" alanina yazar; burada yalnizca
toplanir. Boylece cihazdaki yerel rapor ile sunucudaki rapor ayni puani gosterir.
"""
from datetime import datetime

AD = {"duragan": "durağan", "elde": "elde taşıma", "arac": "araç titreşimi", "dusme": "düşme",
      "firlatma": "fırlatma", "devrilme": "devrilme", "bilinmeyen": "bilinmeyen hareket", "yok": "-"}
YON = {"duz": "düz", "ters": "ters", "yan": "yan"}


def sure_yaz(s: float) -> str:
    s = int(round(s))
    if s < 60:
        return f"{s} sn"
    m = s // 60
    if m < 60:
        return f"{m} dk {s % 60} sn"
    return f"{m // 60} sa {m % 60} dk"


def _sureler(olaylar: list, tur: str, alan: str, durum: dict | None) -> dict:
    """Bir degerin (yon / tasima durumu) ayni acilis icinde ne kadar surdugu (saniye)."""
    son = {}
    for e in olaylar:
        son[e["boot"]] = max(son.get(e["boot"], 0), e["up"])
    if durum and durum.get("boot") is not None and durum.get("up") is not None:
        son[durum["boot"]] = max(son.get(durum["boot"], 0), durum["up"])
    liste = [e for e in olaylar if e.get("k") == tur]
    out = {}
    for i, e in enumerate(liste):
        sonraki = liste[i + 1] if i + 1 < len(liste) else None
        bitis = sonraki["up"] if sonraki and sonraki["boot"] == e["boot"] else son.get(e["boot"], e["up"])
        out[e.get(alan)] = out.get(e.get(alan), 0) + max(0, bitis - e["up"]) / 1000
    return out


def ozet_cikar(olaylar: list, durum: dict | None = None) -> dict:
    pen = sum(float(e.get("pen", 0) or 0) for e in olaylar)
    anlik = [e for e in olaylar if e.get("k") == "olay"]
    say = {c: sum(1 for e in anlik if e.get("cls") == c) for c in ("dusme", "firlatma", "devrilme", "bilinmeyen")}
    dusmeler = [e for e in anlik if e.get("cls") == "dusme"]
    ortam = [e for e in olaylar if e.get("k") == "ortam"]
    sicak = [e["T"] for e in ortam if e.get("T") is not None]
    nem = [e["H"] for e in ortam if e.get("H") is not None]
    zamanli = [e["ts"] for e in olaylar if e.get("ts")]
    isik = [e for e in olaylar if e.get("k") == "isik"]
    yeniden = [e for e in olaylar if e.get("k") == "boot" and e.get("neden") != "yeni_yolculuk"]
    return {
        "puan": max(0, round(100 - pen)),
        "toplam_ceza": round(pen, 1),
        "olay_sayilari": say,
        "en_yuksek_dusme_cm": round(max((e.get("h", 0) or 0 for e in dusmeler), default=0)),
        "en_sert_darbe_g": round(max((e.get("g", 0) or 0 for e in anlik), default=0), 1),
        "yon_sureleri_sn": {k: round(v) for k, v in _sureler(olaylar, "yon", "yon", durum).items()},
        "tasima_sureleri_sn": {k: round(v) for k, v in _sureler(olaylar, "durum", "cls", durum).items()},
        "kutu_acilma": sum(1 for e in isik if e.get("acik")),
        "yolda_acilip_kapatilma": sum(1 for e in isik if not e.get("acik") and e.get("pen")),
        "sicaklik_min": min(sicak) if sicak else None,
        "sicaklik_max": max(sicak) if sicak else None,
        "nem_max": max(nem) if nem else None,
        "ortam_siniri_asildi": any(e.get("uyari") for e in ortam),
        "guc_kesintisi": max(0, len(yeniden) - 1),
        "baslangic": min(zamanli) if zamanli else None,
        "bitis": max(zamanli) if zamanli else None,
        "kayit_sayisi": len(olaylar),
    }


def ozet_metni(o: dict) -> str:
    """Dil modeli olmadan uretilen, sablon tabanli Turkce ozet (yedek ve Telegram /durum icin)."""
    c = [f"Taşıma puanı: {o['puan']}/100."]
    s = o["olay_sayilari"]
    p = []
    if s["dusme"]:
        p.append(f"{s['dusme']} düşme (en yükseği yaklaşık {o['en_yuksek_dusme_cm']} cm)")
    if s["firlatma"]:
        p.append(f"{s['firlatma']} fırlatma")
    if s["devrilme"]:
        p.append(f"{s['devrilme']} devrilme")
    if s["bilinmeyen"]:
        p.append(f"{s['bilinmeyen']} tanımlanamayan sert hareket")
    c.append("Paket yolda " + ", ".join(p) + " yaşadı." if p else
             "Düşme, fırlatma veya devrilme kaydedilmedi.")
    ters = o["yon_sureleri_sn"].get("ters", 0)
    if ters:
        c.append(f"Toplam {sure_yaz(ters)} ters durdu.")
    if o["yolda_acilip_kapatilma"]:
        c.append(f"Kutu yolda {o['yolda_acilip_kapatilma']} kez açılıp kapatıldı.")
    elif o["kutu_acilma"]:
        c.append(f"Kutu {o['kutu_acilma']} kez açıldı.")
    t = o["tasima_sureleri_sn"]
    if t.get("arac") or t.get("elde"):
        c.append(f"Araçta {sure_yaz(t.get('arac', 0))}, elde {sure_yaz(t.get('elde', 0))} taşındı.")
    if o["sicaklik_min"] is not None:
        c.append(f"Sıcaklık {o['sicaklik_min']}–{o['sicaklik_max']} °C aralığında kaldı.")
    if o["ortam_siniri_asildi"]:
        c.append("Sıcaklık veya nem sınır değerlerin dışına çıktı.")
    return " ".join(c)


def saat_yaz(ts) -> str:
    return datetime.fromtimestamp(ts).strftime("%d.%m %H:%M:%S") if ts else "saat bilinmiyor"


def olay_satiri(e: dict) -> str | None:
    """Tek olayin insan tarafindan okunur Turkce karsiligi (bildirim ve dil modeli baglami icin)."""
    k = e.get("k")
    if k == "olay":
        s = AD.get(e.get("cls"), e.get("cls", "?")).capitalize()
        if e.get("cls") == "dusme" and e.get("h"):
            s += f", yaklaşık {round(e['h'])} cm"
        if e.get("ff"):
            s += f", {e['ff']} ms havada"
        if e.get("g"):
            s += f", darbe {e['g']} g"
        if e.get("conf") is not None:
            s += f" (güven {e['conf']:.2f})"
        return s
    if k == "durum":
        return f"Taşıma durumu: {AD.get(e.get('cls'), e.get('cls'))}"
    if k == "yon":
        return f"Yön değişti: {YON.get(e.get('yon'), e.get('yon'))}"
    if k == "isik":
        if e.get("acik"):
            return "Kutu açıldı (içeri ışık girdi)"
        return "Kutu kapandı" + (" (yolda açılıp kapatıldı)" if e.get("pen") else "")
    if k == "ortam":
        return f"Ortam: {e.get('T')} °C, %{e.get('H')} nem" + (" — SINIR DIŞI" if e.get("uyari") else "")
    if k == "boot":
        return f"Cihaz başladı ({e.get('neden')})"
    return None
