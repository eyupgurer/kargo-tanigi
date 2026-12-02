"""SQLite veritabani: olaylar, cihaz saatleri ve son durum.

Olaylar (cihaz, sira no) ikilisiyle tekildir; cihaz ayni olayi tekrar gonderirse
ikinci kopya yok sayilir. Boylece "en az bir kez" teslimat, "tam bir kez" kayda donusur.
"""
import json
import sqlite3
import threading
import time

SEMA = """
CREATE TABLE IF NOT EXISTS olay (
  id    INTEGER PRIMARY KEY,
  dev   TEXT NOT NULL,
  seq   INTEGER NOT NULL,
  trip  TEXT NOT NULL,
  boot  INTEGER NOT NULL,
  up    INTEGER NOT NULL,      -- cihaz acilisindan beri ms
  t     INTEGER NOT NULL,      -- cihazin bildigi saat (epoch sn), bilinmiyorsa 0
  k     TEXT NOT NULL,         -- olay turu: olay / durum / yon / isik / ortam / boot
  pen   REAL NOT NULL DEFAULT 0,
  govde TEXT NOT NULL,         -- olayin tum JSON'u
  alindi REAL NOT NULL,
  UNIQUE (dev, seq)
);
CREATE INDEX IF NOT EXISTS olay_dev_trip ON olay (dev, trip, seq);
CREATE TABLE IF NOT EXISTS saat (
  dev TEXT NOT NULL, boot INTEGER NOT NULL,
  ofset REAL NOT NULL,         -- epoch = ofset + up/1000
  kaynak TEXT NOT NULL,        -- 'cihaz' (NTP/telefon) ya da 'sunucu' (alis anindan tahmin)
  PRIMARY KEY (dev, boot)
);
CREATE TABLE IF NOT EXISTS durum (
  dev TEXT PRIMARY KEY, govde TEXT NOT NULL, alindi REAL NOT NULL
);
"""


class DB:
    def __init__(self, yol: str):
        self.c = sqlite3.connect(yol, check_same_thread=False)
        self.c.row_factory = sqlite3.Row
        self.kilit = threading.Lock()
        with self.kilit:
            self.c.executescript(SEMA)
            self.c.commit()

    def olay_ekle(self, dev: str, e: dict) -> bool:
        """Olayi yazar. Yeni kayitsa True, daha once alinmissa False."""
        with self.kilit:
            cur = self.c.execute(
                "INSERT OR IGNORE INTO olay (dev,seq,trip,boot,up,t,k,pen,govde,alindi) VALUES (?,?,?,?,?,?,?,?,?,?)",
                (dev, int(e["seq"]), str(e.get("trip", "")), int(e.get("boot", 0)), int(e.get("up", 0)),
                 int(e.get("t", 0)), str(e.get("k", "")), float(e.get("pen", 0) or 0),
                 json.dumps(e, ensure_ascii=False), time.time()),
            )
            self.c.commit()
            yeni = cur.rowcount == 1
        if int(e.get("t", 0)) > 0:
            self.saat_yaz(dev, int(e.get("boot", 0)), e["t"] - e.get("up", 0) / 1000, "cihaz")
        return yeni

    def saat_yaz(self, dev: str, boot: int, ofset: float, kaynak: str):
        with self.kilit:
            r = self.c.execute("SELECT kaynak FROM saat WHERE dev=? AND boot=?", (dev, boot)).fetchone()
            if r and r["kaynak"] == "cihaz" and kaynak == "sunucu":
                return                      # cihazin kendi saati daha guvenilir
            if r and r["kaynak"] == "sunucu" and kaynak == "sunucu":
                return                      # ilk tahmin en az gecikmeli olandir
            self.c.execute("INSERT OR REPLACE INTO saat (dev,boot,ofset,kaynak) VALUES (?,?,?,?)",
                           (dev, boot, ofset, kaynak))
            self.c.commit()

    def durum_yaz(self, dev: str, govde: dict):
        with self.kilit:
            onceki = self.c.execute("SELECT govde FROM durum WHERE dev=?", (dev,)).fetchone()
            if onceki and not govde.get("online", False):
                # "cevrimdisi" mesaji yalnizca bayragi degistirir, son bilinen degerler kalir
                eski = json.loads(onceki["govde"])
                eski["online"] = False
                govde = eski
            self.c.execute("INSERT OR REPLACE INTO durum (dev,govde,alindi) VALUES (?,?,?)",
                           (dev, json.dumps(govde, ensure_ascii=False), time.time()))
            self.c.commit()

    def durum(self, dev: str):
        with self.kilit:
            r = self.c.execute("SELECT govde, alindi FROM durum WHERE dev=?", (dev,)).fetchone()
        if not r:
            return None
        d = json.loads(r["govde"])
        d["alindi"] = r["alindi"]
        return d

    def cihazlar(self) -> list:
        with self.kilit:
            rows = self.c.execute(
                "SELECT dev, trip, MIN(seq) AS ilk, MAX(seq) AS son, COUNT(*) AS n FROM olay "
                "GROUP BY dev, trip ORDER BY dev, son DESC").fetchall()
            devs = {r["dev"] for r in self.c.execute("SELECT dev FROM durum").fetchall()}
        out = {}
        for r in rows:
            out.setdefault(r["dev"], []).append({"trip": r["trip"], "olay_sayisi": r["n"], "son_seq": r["son"]})
        for d in devs:
            out.setdefault(d, [])
        return [{"dev": d, "yolculuklar": t, "durum": self.durum(d)} for d, t in sorted(out.items())]

    def son_yolculuk(self):
        """En son olay alinan (cihaz, yolculuk)."""
        with self.kilit:
            r = self.c.execute("SELECT dev, trip FROM olay ORDER BY alindi DESC, id DESC LIMIT 1").fetchone()
        return (r["dev"], r["trip"]) if r else (None, None)

    def olaylar(self, dev: str, trip: str) -> list:
        """Yolculugun olaylari, sira numarasina gore. Her olaya cozulmus zaman ('ts') eklenir."""
        with self.kilit:
            rows = self.c.execute("SELECT govde FROM olay WHERE dev=? AND trip=? ORDER BY seq", (dev, trip)).fetchall()
            saat = {r["boot"]: r["ofset"] for r in
                    self.c.execute("SELECT boot, ofset FROM saat WHERE dev=?", (dev,)).fetchall()}
        out = []
        for r in rows:
            e = json.loads(r["govde"])
            once = e.get("once", 0) / 1000          # olay, kayit anindan bu kadar once oldu
            if e.get("t", 0) > 0:
                e["ts"] = e["t"] - once
            elif e.get("boot") in saat:
                e["ts"] = saat[e["boot"]] + e.get("up", 0) / 1000 - once
            else:
                e["ts"] = None
            out.append(e)
        return out
