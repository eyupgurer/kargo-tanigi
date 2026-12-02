#!/usr/bin/env python3
"""Sahte cihaz: gercek ESP32 olmadan sunucuyu denemek icin.

Ornek bir yolculugun olaylarini cihazla ayni bicimde MQTT'ye yollar, sunucudan
onay (ack) bekler ve onaylanmayanlari tekrar gonderir.

  python tools/sahte_cihaz.py                    # yerel Mosquitto'ya senaryoyu yolla
  python tools/sahte_cihaz.py --host 192.168.1.5 --tekrar   # olaylari iki kez yolla (tekrar testi)
"""
import argparse
import json
import random
import time

import paho.mqtt.client as mqtt

p = argparse.ArgumentParser()
p.add_argument("--host", default="localhost")
p.add_argument("--port", type=int, default=1883)
p.add_argument("--dev", default="kt-test")
p.add_argument("--trip", default=None, help="yolculuk kimligi (varsayilan: rastgele)")
p.add_argument("--tekrar", action="store_true", help="her olayi iki kez gonder (sunucu ayiklamali)")
a = p.parse_args()

trip = a.trip or f"{random.randrange(65536):04x}"
SENARYO = [  # (acilistan sonra saniye, olay govdesi)
    (1, {"k": "boot", "neden": "guc_verildi"}),
    (2, {"k": "ortam", "T": 22.5, "H": 41, "uyari": 0, "pen": 0}),
    (4, {"k": "yon", "yon": "duz", "pen": 0}),
    (6, {"k": "durum", "cls": "duragan", "conf": 0.98, "anom": 0.02, "pen": 0}),
    (12, {"k": "isik", "acik": 0, "pen": 0}),
    (40, {"k": "durum", "cls": "elde", "conf": 0.91, "anom": 0.05, "pen": 0}),
    (95, {"k": "olay", "cls": "devrilme", "conf": 0.84, "anom": 0.08, "kural": "devrilme", "g": 1.9, "ff": 0, "h": 0, "once": 1200, "pen": 4}),
    (97, {"k": "yon", "yon": "yan", "pen": 0}),
    (130, {"k": "yon", "yon": "duz", "pen": 0}),
    (150, {"k": "durum", "cls": "arac", "conf": 0.88, "anom": 0.04, "pen": 0}),
    (900, {"k": "ortam", "T": 27.0, "H": 38, "uyari": 0, "pen": 0}),
    (1500, {"k": "durum", "cls": "elde", "conf": 0.9, "anom": 0.06, "pen": 0}),
    (1530, {"k": "olay", "cls": "dusme", "conf": 0.96, "anom": 0.03, "kural": "dusme", "g": 7.8, "ff": 390, "h": 75, "once": 1210, "pen": 23}),
    (1533, {"k": "yon", "yon": "ters", "pen": 5}),
    (1700, {"k": "yon", "yon": "duz", "pen": 0}),
    (1720, {"k": "olay", "cls": "firlatma", "conf": 0.81, "anom": 0.1, "kural": "firlatma", "g": 5.2, "ff": 310, "h": 0, "once": 1190, "pen": 20}),
    (1800, {"k": "durum", "cls": "duragan", "conf": 0.97, "anom": 0.02, "pen": 0}),
    (2400, {"k": "isik", "acik": 1, "pen": 0}),
]
son_up = (SENARYO[-1][0] + 5) * 1000
onay = set()


def ack_geldi(c, u, msg):
    onay.add(json.loads(msg.payload)["seq"])


c = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id=a.dev)
c.on_message = ack_geldi
c.connect(a.host, a.port)
c.subscribe(f"kargo/{a.dev}/ack", 1)
c.loop_start()
time.sleep(0.5)

boot = int(time.time()) % 100000
taban = int(time.time()) % 1000000 * 100       # her calistirmada farkli sira numaralari
# Cihaz gibi: once durum (saat bilgisi), sonra saatsiz olaylar (t=0, sunucu saati kendi cozer)
durum = {"online": True, "dev": a.dev, "trip": trip, "boot": boot, "up": son_up, "t": 0, "puan": 48,
         "durum": "duragan", "yon": "duz", "T": 24.0, "H": 40, "isik": 1, "bekleyen": len(SENARYO),
         "son_seq": taban + len(SENARYO), "mod": "calisma", "etiket": "", "kayit_n": 0, "gt": "", "test_n": 0,
         "yz": 1, "kayip": 0, "fw": "sahte"}
c.publish(f"kargo/{a.dev}/durum", json.dumps(durum), retain=True)

olaylar = []
for i, (sn, govde) in enumerate(SENARYO, start=1):
    olaylar.append({"seq": taban + i, "trip": trip, "boot": boot, "up": sn * 1000, "t": 0, **govde})
for e in olaylar:
    for _ in range(2 if a.tekrar else 1):
        c.publish(f"kargo/{a.dev}/olay", json.dumps(e))

bitis = time.time() + 5
while time.time() < bitis and len(onay) < len(olaylar):
    time.sleep(0.1)
durum["bekleyen"] = len(olaylar) - len(onay)
c.publish(f"kargo/{a.dev}/durum", json.dumps(durum), retain=True)
time.sleep(0.3)
c.loop_stop()
print(f"cihaz={a.dev} yolculuk={trip}: {len(olaylar)} olay gönderildi, {len(onay)} onay alındı")
raise SystemExit(0 if len(onay) == len(olaylar) else 1)
