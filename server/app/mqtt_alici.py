"""MQTT alicisi: cihazlardan gelen olaylari veritabanina yazar ve onaylar.

Konular:
  kargo/<cihaz>/olay   cihaz -> sunucu : tek olay (JSON)
  kargo/<cihaz>/durum  cihaz -> sunucu : anlik durum (kalici mesaj; baglanti koparsa "online": false)
  kargo/<cihaz>/ack    sunucu -> cihaz : {"seq": N}  = "N numarali olay veritabanina yazildi"
"""
import json
import logging
import time

import paho.mqtt.client as mqtt

from . import config
from .db import DB

log = logging.getLogger("mqtt")


class Alici:
    def __init__(self, db: DB, olay_geldi=None, durum_geldi=None):
        self.db = db
        self.olay_geldi = olay_geldi      # (dev, olay, yeni_mi) -> None ; MQTT is parcaciginda cagrilir
        self.durum_geldi = durum_geldi
        self.bagli = False
        self.c = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id="kargo-sunucu")
        if config.MQTT_USER:
            self.c.username_pw_set(config.MQTT_USER, config.MQTT_PASS)
        self.c.on_connect = self._baglandi
        self.c.on_disconnect = self._koptu
        self.c.on_message = self._mesaj
        self.c.reconnect_delay_set(1, 15)

    def baslat(self):
        self.c.connect_async(config.MQTT_HOST, config.MQTT_PORT, keepalive=30)
        self.c.loop_start()

    def durdur(self):
        self.c.loop_stop()
        self.c.disconnect()

    def _baglandi(self, c, userdata, flags, rc, props=None):
        self.bagli = True
        log.info("MQTT sunucusuna bağlandı (%s:%s)", config.MQTT_HOST, config.MQTT_PORT)
        c.subscribe([("kargo/+/olay", 1), ("kargo/+/durum", 1)])

    def _koptu(self, c, userdata, flags, rc, props=None):
        self.bagli = False
        log.warning("MQTT bağlantısı koptu, yeniden denenecek")

    def _mesaj(self, c, userdata, msg):
        try:
            _, dev, tur = msg.topic.split("/")
            veri = json.loads(msg.payload.decode("utf-8"))
            if not isinstance(veri, dict):
                return
        except Exception:
            log.warning("çözülemeyen mesaj: %s", msg.topic)
            return
        try:
            if tur == "olay":
                if "seq" not in veri:
                    return
                yeni = self.db.olay_ekle(dev, veri)
                # Onay, kayit diske yazildiktan SONRA gonderilir (tekrar gelen olay da onaylanir)
                c.publish(f"kargo/{dev}/ack", json.dumps({"seq": int(veri["seq"])}), qos=1)
                if self.olay_geldi:
                    self.olay_geldi(dev, veri, yeni)
            elif tur == "durum":
                if veri.get("online") and veri.get("up") is not None and not msg.retain:
                    # Cihazin saat bilgisi: kendi saati varsa o, yoksa mesajin alindigi an
                    if veri.get("t", 0) > 0:
                        self.db.saat_yaz(dev, int(veri.get("boot", 0)), veri["t"] - veri["up"] / 1000, "cihaz")
                    else:
                        self.db.saat_yaz(dev, int(veri.get("boot", 0)), time.time() - veri["up"] / 1000, "sunucu")
                if msg.retain and veri.get("online"):
                    veri["online"] = False      # eski (kalici) mesaj: cihaz su an bagli olmayabilir
                self.db.durum_yaz(dev, veri)
                if self.durum_geldi:
                    self.durum_geldi(dev, veri)
        except Exception:
            log.exception("mesaj işlenemedi")
