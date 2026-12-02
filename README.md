# Kargo Tanığı

Paketin içine konan ESP32'li cihaz yolculuktaki olayları (düşme, fırlatma, devrilme, taşıma biçimi, yön, kutunun açılması, sıcaklık/nem) cihaz üzerinde sınıflandırır, internetsiz kaydeder, teslimatta kendi WiFi ağından rapor sunar ve bilinen bir ağa ulaşınca sunucuya eksiksiz aktarır.

Donanım kurulumu için: [docs/Donanim_Kurulum.pdf](docs/Donanim_Kurulum.pdf) · Proje fikri: [docs/Kargo_Tanigi_Proje_Fikri_1_Sayfa.pdf](docs/Kargo_Tanigi_Proje_Fikri_1_Sayfa.pdf) · Güncel durum: [DEVIR.md](DEVIR.md)

## Klasörler

| Klasör | İçerik |
|---|---|
| `firmware/kargo_tanigi/` | ESP32 yazılımı (Arduino). Tüm ayarlar `config.h` içinde |
| `server/` | Python servisi: MQTT alıcısı, SQLite, web paneli, Gemini rapor asistanı, Telegram, Blynk |
| `tools/` | `veri_indir.py` (eğitim verisi), `degerlendir.py` (F1 + karışıklık matrisi), `sahte_cihaz.py` (cihazsız deneme) |
| `mosquitto/`, `docker-compose.yml` | MQTT sunucusu ayarı |

## Mimari (5 katman)

Katman adlarını ders slaytlarındaki adlarla eşleştirin.

| Katman | Bu projede |
|---|---|
| Algılama | MPU6050 (100 Hz), DHT11, LM393 ışık sensörü |
| Ağ | WiFi (cihazın kendi ağı + bilinen ağlar), MQTT (Mosquitto) |
| Veri işleme | Cihazda TinyML sınıflandırma ve olay kuyruğu; sunucuda Python servisi + SQLite |
| Uygulama | Web paneli, cihazın yerel rapor sayfası, Blynk, Telegram |
| İş | Taşıma puanı, yapay zekâ yolculuk raporu, alıcıya öneri |

Cihaz içi akış: sensör FIFO'su → 5 sn'lik halka tampon → her saniye 2 sn'lik sürekli pencere (durağan/elde/araç) ve serbest düşüş, darbe ya da hızlı dönüş görülünce tepe noktası ortalanmış 2 sn'lik olay penceresi (düşme/fırlatma/devrilme) → sınıflandırma → flash'taki olay kuyruğu → MQTT.

## 1. Cihaz yazılımını yükleme

**Arduino IDE**

1. Kart yöneticisinden **esp32 (Espressif)** paketini kurun.
2. Kütüphane yöneticisinden kurun: `PubSubClient`, `Adafruit SSD1306`, `Adafruit GFX Library`.
3. `firmware/kargo_tanigi/kargo_tanigi.ino` dosyasını açın.
4. Araçlar menüsü: Kart **ESP32 Dev Module**, Partition Scheme **No OTA (2MB APP/2MB SPIFFS)**. Bu ayar şart; yoksa veri kaydı için yer kalmaz.
5. `gizli.ornek.h` dosyasını aynı klasörde `gizli.h` adıyla kopyalayın; içine WiFi ağını (yalnızca 2,4 GHz) ve `MQTT_HOST`'u (sunucunun çalıştığı bilgisayarın IP'si) yazın. `gizli.h` depoya eklenmez.
6. Yükleyin, seri monitörü 115200'de açın.

**PlatformIO** kullanıyorsanız `firmware/` klasöründe `pio run -t upload` yeterlidir; ayarlar `platformio.ini` içindedir.

Model yüklenene kadar cihaz eşik tabanlı sınıflandırıcıyla çalışır (`USE_EDGE_IMPULSE 0`), yani tüm sistemi model olmadan deneyebilirsiniz.

## 2. Sunucuyu çalıştırma

`server/.env` dosyası hazır (Gemini anahtarı içinde). Yeni bir bilgisayarda `server/.env.example` dosyasını `.env` olarak kopyalayıp doldurun. `.env` dosyasını kimseyle paylaşmayın, depoya eklemeyin.

**Docker ile** (Docker Desktop açıkken, proje kökünde):

```bash
docker compose up --build
```

**Docker'sız** (macOS):

```bash
brew install mosquitto
```

```bash
mosquitto -c mosquitto/mosquitto.conf
```

Başka bir terminalde:

```bash
cd server && python3 -m venv .venv && .venv/bin/pip install -r requirements.txt && .venv/bin/uvicorn app.main:app --host 0.0.0.0 --port 8000
```

Panel: <http://localhost:8000>

Bilgisayarın IP'si (bunu `gizli.h` içindeki `MQTT_HOST`'a yazın):

```bash
ipconfig getifaddr en0
```

Bilgisayar ve ESP32 aynı ağda olmalı. Okul ağı genelde cihazlar arası trafiği engeller; demoda telefon hotspot'u kullanın ve bilgisayarı da ona bağlayın. Hotspot'ta IP değişebilir, demo öncesi kontrol edin.

**Cihaz olmadan deneme:**

```bash
server/.venv/bin/python tools/sahte_cihaz.py
```

Örnek bir yolculuğu MQTT'ye yollar; panelde puan, zaman çizgisi ve olay akışı görünür.

## 3. Veri toplama ve model eğitimi (Edge Impulse)

1. Telefonu cihazın **KargoTanigi-XXXX** ağına bağlayın, açılan sayfada **Veri toplama** sekmesine geçin.
2. Etiketi seçip kaydı başlatın:
   - **durağan / elde / araç**: sürekli kayıt. Her biri için birkaç dakika, farklı koşullarda.
   - **düşme / fırlatma / devrilme**: olay yakalama. Her tekrarda sayaç 1 artar; her sınıf için en az 100 tekrar, farklı ağırlık, dolgu, yükseklik ve yüzeyle.
3. Hafıza yaklaşık 750 pencere alır. Dolmadan bilgisayarı cihazın ağına bağlayıp indirin:
   ```bash
   python3 tools/veri_indir.py --sil
   ```
   Test günü verisini ayrı tutun: `--klasor veri/test`
4. Edge Impulse'ta proje açın, veriyi yükleyin (`edge-impulse-uploader` ya da sitedeki CSV yükleme; etiket dosya adından alınır).
5. Impulse ayarları: pencere **2000 ms**, artış 500 ms, frekans **100 Hz**, 6 eksen. İşleme bloğu Spectral Analysis; öğrenme blokları **Classification** ve **Anomaly Detection (K-means)**.
6. Etiket adları tam olarak şunlar olmalı: `duragan`, `elde`, `arac`, `dusme`, `firlatma`, `devrilme`.
7. Deployment → **Arduino library** → inen zip'i Arduino IDE'de "ZIP kütüphanesi ekle" ile kurun.
8. `config.h`: `USE_EDGE_IMPULSE 1` yapın, `EI_HEADER` satırına kütüphanenin başlık adını yazın (`<proje_adi_inferencing.h>`), yeniden yükleyin.

Birimler: ivme g, dönüş hızı derece/sn ÷ 100. `veri_indir.py` ve `classifier.cpp` aynı birimleri kullanır; birini değiştirirseniz diğerini de değiştirin.

## 4. Değerlendirme

1. Ayrı bir günde cihazın sayfasında **Test** sekmesinden gerçek etiketi seçip testi başlatın, hareketi yapın, durdurun. Her sınıf için tekrarlayın.
2. Cihaz her pencere için yapay zekânın ve eşik tabanlı yöntemin kararını aynı satıra yazar.
3. Bilgisayar cihazın ağındayken:
   ```bash
   python3 tools/degerlendir.py --indir --png
   ```
   Sınıf başına kesinlik, duyarlılık, F1, iki yöntemin karışıklık matrisi ve makro F1 karşılaştırması çıkar.

Cihazın hiç algılamadığı hareketler bu kayıtta görünmez. Yaptığınız tekrar sayısını not edin; kayıttaki satır sayısıyla fark, kaçırılan olay sayısıdır.

## 5. Telegram ve Blynk (isteğe bağlı)

**Telegram:** @BotFather ile bot oluşturun, token'ı `.env` içinde `TELEGRAM_BOT_TOKEN`'a yazın, sunucuyu başlatın, bota `/start` yazın. Botun söylediği sohbet kimliğini `TELEGRAM_CHAT_ID`'ye yazıp sunucuyu yeniden başlatın. Komutlar: `/durum`, `/rapor`, ya da doğrudan soru.

**Blynk:** Şablon oluşturup şu veri akışlarını tanımlayın, cihaz token'ını `BLYNK_TOKEN`'a yazın.

| Pin | Tür | İçerik |
|---|---|---|
| V0 | Integer 0–100 | Taşıma puanı |
| V1 | String | Son olay |
| V2 / V3 | Double | Sıcaklık / nem |
| V4 | Integer | En yüksek düşme (cm) |
| V5 | String | Taşıma durumu |
| V6 | Integer 0–1 | Kutu açık mı |

## Nasıl çalışır: kısa başvuru

**Taşıma puanı** = 100 − ceza puanları toplamı. Cezayı cihaz hesaplar, sunucu yalnızca toplar.

| Olay | Ceza |
|---|---|
| Düşme | 4 + 0,25 × yükseklik (cm), 5–35 arası |
| Fırlatma | 15 + darbe (g), en çok 25 |
| Devrilme | 4 |
| Bilinmeyen sert hareket | 3 |
| Ters çevrilme | 5 |
| Kutunun yolda açılıp kapatılması | 10 (teslimattaki açılış cezasızdır) |
| Sıcaklık/nem sınır dışı | 5 |

**Düşme yüksekliği:** serbest düşüş süresinden, h = ½·g·t².

**MQTT konuları:** `kargo/<cihaz>/olay` (her olay), `kargo/<cihaz>/durum` (10 sn'de bir, kalıcı), `kargo/<cihaz>/ack` (sunucudan cihaza onay). Cihaz, sunucu onaylayana kadar olayı tekrar gönderir; sunucu tekrarları sıra numarasından ayıklar.

**Saat:** Cihazda pil ve saat çipi yoktur. Olaylar "açılıştan beri geçen süre" ile kaydedilir; gerçek saat, telefon rapor sayfasını açınca ya da cihaz internete çıkınca öğrenilir ve geriye dönük hesaplanır.

**Tuş:** Karttaki BOOT tuşuna 3 sn basılı tutmak yeni yolculuk başlatır (kayıtlar silinir).

## Güncel durum

Neyin çalıştığı, neyin denenmediği ve sıradaki işler için: [DEVIR.md](DEVIR.md)
