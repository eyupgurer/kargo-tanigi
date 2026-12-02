"""Telegram botu (uyari + soru-yanit) ve Blynk koprusu."""
import asyncio
import logging

import httpx

from . import asistan, config
from .db import DB
from .ozet import olay_satiri, ozet_cikar, ozet_metni

log = logging.getLogger("bildirim")


def uyari_gerekir(e: dict) -> bool:
    k = e.get("k")
    return (k == "olay"
            or (k == "isik" and (e.get("acik") or e.get("pen")))
            or (k == "yon" and e.get("yon") == "ters")
            or (k == "ortam" and e.get("uyari"))
            or (k == "durum" and e.get("cls") == "bilinmeyen"))


class Bildirici:
    """Yeni olaylari kisa sure biriktirip tek mesajda bildirir.

    Cihaz yolda biriktirdigi yuzlerce olayi bir anda aktardiginda Telegram'a
    yuzlerce mesaj gitmesin diye 3 saniyelik bekleme vardir.
    """

    def __init__(self, db: DB):
        self.db = db
        self.loop: asyncio.AbstractEventLoop | None = None
        self.bekleyen: dict[str, list] = {}
        self.zamanlayici: dict[str, asyncio.TimerHandle] = {}
        self.http = httpx.AsyncClient(timeout=40)
        self.durum_zamani: dict[str, float] = {}

    # --- MQTT is parcacigindan cagrilir ---
    def olay(self, dev: str, e: dict, yeni: bool):
        if yeni and self.loop:
            self.loop.call_soon_threadsafe(self._ekle, dev, e)

    def durum(self, dev: str, d: dict):
        if self.loop and d.get("online"):
            self.loop.call_soon_threadsafe(self._durum, dev, d)

    # --- asyncio tarafi ---
    def _ekle(self, dev: str, e: dict):
        self.bekleyen.setdefault(dev, []).append(e)
        if dev in self.zamanlayici:
            self.zamanlayici[dev].cancel()
        self.zamanlayici[dev] = self.loop.call_later(3.0, lambda: asyncio.ensure_future(self._gonder(dev)))

    def _durum(self, dev: str, d: dict):
        # Blynk'e en cok 15 saniyede bir yaz
        simdi = self.loop.time()
        if simdi - self.durum_zamani.get(dev, 0) >= 15:
            self.durum_zamani[dev] = simdi
            asyncio.ensure_future(self.blynk_guncelle(dev))

    async def _gonder(self, dev: str):
        olaylar = self.bekleyen.pop(dev, [])
        self.zamanlayici.pop(dev, None)
        onemli = [e for e in olaylar if uyari_gerekir(e)]
        await self.blynk_guncelle(dev)
        if not onemli:
            return
        trip = onemli[-1].get("trip", "")
        o = ozet_cikar(self.db.olaylar(dev, trip), self.db.durum(dev))
        if len(onemli) <= 5:
            govde = "\n".join("• " + (olay_satiri(e) or "?") for e in onemli)
        else:
            govde = f"{len(olaylar)} kayıt aktarıldı, {len(onemli)} tanesi önemli.\n" + ozet_metni(o)
        await self.telegram_gonder(f"📦 Kargo Tanığı ({dev})\n{govde}\nPuan: {o['puan']}/100")

    # --- Telegram ---
    async def telegram_gonder(self, metin: str, chat_id: str | None = None):
        chat_id = chat_id or config.TELEGRAM_CHAT_ID
        if not (config.TELEGRAM_BOT_TOKEN and chat_id):
            return
        try:
            await self.http.post(f"https://api.telegram.org/bot{config.TELEGRAM_BOT_TOKEN}/sendMessage",
                                 json={"chat_id": chat_id, "text": metin[:4000]})
        except Exception as e:
            log.warning("Telegram gönderilemedi: %s", type(e).__name__)

    async def telegram_dinle(self):
        """Bota yazilan mesajlari uzun yoklama (long polling) ile okur."""
        if not config.TELEGRAM_BOT_TOKEN:
            return
        url = f"https://api.telegram.org/bot{config.TELEGRAM_BOT_TOKEN}/getUpdates"
        ofset = 0
        while True:
            try:
                r = await self.http.get(url, params={"timeout": 25, "offset": ofset})
                for g in r.json().get("result", []):
                    ofset = g["update_id"] + 1
                    m = g.get("message") or {}
                    if m.get("text"):
                        await self._telegram_mesaj(str(m["chat"]["id"]), m["text"].strip())
            except asyncio.CancelledError:
                raise
            except Exception as e:
                log.warning("Telegram yoklama hatası: %s", type(e).__name__)
                await asyncio.sleep(5)

    async def _telegram_mesaj(self, chat: str, metin: str):
        if not config.TELEGRAM_CHAT_ID:
            await self.telegram_gonder(f"Merhaba! Sohbet kimliğiniz: {chat}\nBunu sunucudaki .env dosyasında "
                                       f"TELEGRAM_CHAT_ID satırına yazıp sunucuyu yeniden başlatın.", chat)
            return
        if chat != config.TELEGRAM_CHAT_ID:
            return                                   # yetkisiz sohbet: yanit verme
        dev, trip = self.db.son_yolculuk()
        if metin.startswith("/start") or metin.startswith("/yardim"):
            await self.telegram_gonder("Kargo Tanığı botu.\n/durum – anlık özet\n/rapor – yapay zekâ yolculuk raporu\n"
                                       "Ya da doğrudan soru yazın: \"Paket kaç kez düştü?\"", chat)
            return
        if not dev:
            await self.telegram_gonder("Henüz hiçbir cihazdan kayıt gelmedi.", chat)
            return
        olaylar, durum = self.db.olaylar(dev, trip), self.db.durum(dev)
        if metin.startswith("/durum"):
            await self.telegram_gonder(f"{dev} / yolculuk {trip}\n" + ozet_metni(ozet_cikar(olaylar, durum)), chat)
        elif metin.startswith("/rapor"):
            await self.telegram_gonder((await asistan.rapor(olaylar, durum))["metin"], chat)
        else:
            await self.telegram_gonder((await asistan.soru(olaylar, durum, metin))["metin"], chat)

    # --- Blynk ---
    async def blynk_guncelle(self, dev: str):
        if not config.BLYNK_TOKEN:
            return
        d = self.db.durum(dev) or {}
        trip = d.get("trip")
        olaylar = self.db.olaylar(dev, trip) if trip else []
        o = ozet_cikar(olaylar, d)
        anlik = [e for e in olaylar if e.get("k") == "olay"]
        p = {"token": config.BLYNK_TOKEN, "V0": o["puan"],
             "V1": (olay_satiri(anlik[-1]) if anlik else "olay yok")[:60],
             "V4": o["en_yuksek_dusme_cm"], "V5": d.get("durum", "-"), "V6": 1 if d.get("isik") else 0}
        if d.get("T") is not None:
            p["V2"], p["V3"] = d["T"], d["H"]
        try:
            await self.http.get(f"https://{config.BLYNK_HOST}/external/api/batch/update", params=p)
        except Exception as e:
            log.warning("Blynk güncellenemedi: %s", type(e).__name__)
