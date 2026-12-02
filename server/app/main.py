"""Kargo Tanigi sunucusu: MQTT alicisi + veritabani + web paneli + rapor asistani.

Calistirma:   uvicorn app.main:app --host 0.0.0.0 --port 8000
"""
import asyncio
import logging
import time
from contextlib import asynccontextmanager
from pathlib import Path

from fastapi import FastAPI, HTTPException
from fastapi.responses import FileResponse
from pydantic import BaseModel

from . import asistan, config
from .bildirim import Bildirici
from .db import DB
from .mqtt_alici import Alici
from .ozet import ozet_cikar, ozet_metni

logging.basicConfig(level=logging.INFO, format="%(asctime)s %(name)s: %(message)s")

db = DB(config.DB_PATH)
bildirici = Bildirici(db)
alici = Alici(db, olay_geldi=bildirici.olay, durum_geldi=bildirici.durum)


@asynccontextmanager
async def yasam(app: FastAPI):
    bildirici.loop = asyncio.get_running_loop()
    alici.baslat()
    tg = asyncio.create_task(bildirici.telegram_dinle())
    yield
    tg.cancel()
    alici.durdur()


app = FastAPI(title="Kargo Tanığı", lifespan=yasam)
STATIK = Path(__file__).parent / "static"


class Istek(BaseModel):
    dev: str
    trip: str
    soru: str = ""


def _cevrimici(d: dict | None) -> bool:
    # Cihaz 10 sn'de bir durum yollar; 35 sn sessizlik = cevrimdisi
    return bool(d and d.get("online") and time.time() - d.get("alindi", 0) < 35)


@app.get("/")
def panel():
    return FileResponse(STATIK / "index.html")


@app.get("/api/cihazlar")
def cihazlar():
    liste = db.cihazlar()
    for c in liste:
        c["cevrimici"] = _cevrimici(c["durum"])
    return {"cihazlar": liste, "mqtt_bagli": alici.bagli, "model": config.GEMINI_MODEL,
            "asistan_hazir": bool(config.GEMINI_API_KEY)}


@app.get("/api/yolculuk")
def yolculuk(dev: str, trip: str):
    olaylar = db.olaylar(dev, trip)
    durum = db.durum(dev)
    # Canli durum yalnizca cihazin su anki yolculuguna aittir
    guncel = durum if durum and durum.get("trip") == trip else None
    o = ozet_cikar(olaylar, guncel)
    return {"olaylar": olaylar, "ozet": o, "ozet_metni": ozet_metni(o), "durum": guncel,
            "cevrimici": _cevrimici(guncel)}


@app.post("/api/rapor")
async def rapor(i: Istek):
    olaylar = db.olaylar(i.dev, i.trip)
    return await asistan.rapor(olaylar, db.durum(i.dev))


@app.post("/api/soru")
async def soru(i: Istek):
    if not i.soru.strip():
        raise HTTPException(400, "Soru boş olamaz.")
    return await asistan.soru(db.olaylar(i.dev, i.trip), db.durum(i.dev), i.soru)
