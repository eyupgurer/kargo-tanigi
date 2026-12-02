# Devir notu (2 Aralık 2026)

Bu dosya projeye başka bir hesaptan / oturumdan devam edecek kişi (ya da yapay zekâ asistanı) içindir. Önce bunu, sonra [README.md](README.md) dosyasını okuyun.

## Proje

IoT dersi projesi: "Kargo Tanığı: Yapay Zekâ ile Paket Taşıma Takibi" ([proje fikri](docs/Kargo_Tanigi_Proje_Fikri_1_Sayfa.pdf)). Takvim: ilk çalışan sürüm 13 Aralık, ekler 27 Aralık, gerçek kargo denemesi 28 Aralık – 3 Ocak.

## Donanım (kurulu ve çalışıyor)

| Parça | Bağlantı | Not |
|---|---|---|
| ESP32 DevKitC 38 pin (ESP-WROOM-32, micro-USB) | – | Seri port macOS'ta `/dev/cu.usbserial-0001`, cihaz kimliği `kt-ed08`, kendi ağı `KargoTanigi-ED08` |
| Hareket sensörü | SDA G21, SCL G22, 3V3 | Modül **MPU6500** çıktı (WHO_AM_I 0x70), sürücü destekliyor; adres 0x68 |
| OLED 0,96" SSD1306 | SDA G21, SCL G22, 3V3 | Adres 0x3C. Bir kez kablo temassızlığı yaptı; sabitleyin |
| DHT11 (S / + / −) | S → G4, + → 3V3, − → GND | Hazır kütüphane (DHTesp) bu kartta sürekli sağlama hatası verdi; `kargo_tanigi.ino` içindeki `dhtRead()` kendi okuyucumuz |
| LM393 ışık sensörü | DO → G27, AO → G34 | Eşik sınırda, sahte "kutu açıldı" üretiyor; mavi potla ayarlanmalı |
| Güç | Powerbank (pil yok, saat çipi yok) | Cihazın WiFi ağı hep açık, powerbank kapanmasın diye |

## Çalıştığı doğrulananlar

- Yazılım derleniyor ve kartta çalışıyor (PlatformIO, `esp32dev`, `no_ota.csv`).
- Tüm sensörler okunuyor; olaylar flash'a yazılıyor.
- 2,4 GHz hotspot üzerinden WiFi + MQTT; biriken kayıtlar sunucuya aktarıldı, onay (ack) ve tekrar ayıklama çalışıyor.
- Sunucu, veritabanı, web paneli gerçek cihazla çalışıyor. Cihazın kendi sayfası (`/api/status`) yanıt veriyor.
- Yeni yolculuk başlatma (`POST /api/trip/new` ya da BOOT tuşu 3 sn).

## Henüz yapılmayan / doğrulanmayan

1. **Veri toplama ve Edge Impulse modeli.** Şu an eşik tabanlı sınıflandırıcı çalışıyor (`USE_EDGE_IMPULSE 0`). Eşikler tahmini: masada dururken bir kez "araç" dedi. `USE_EDGE_IMPULSE 1` yolu hiç derlenmedi.
2. **Gemini raporu.** Anahtar geçerli, `gemini-4-hydrogen` model listesinde var, ama `generateContent` her denemede 503 ya da zaman aşımı verdi. Sistem bu durumda şablon özete düşüyor (bu yol çalışıyor). Tekrar denemek için: `cd server && python -m app.gemini`.
3. **Telegram ve Blynk.** Kod var, token olmadığı için denenmedi.
4. **Docker compose.** Denenmedi. Geliştirme sırasında Mosquitto yerine geçici bir Python MQTT sunucusu (amqtt) kullanıldı; kalıcı kurulum için README'deki Mosquitto adımları.
5. **Değerlendirme** (F1, karışıklık matrisi): araçlar örnek veriyle denendi, gerçek veriyle değil.
6. **OLED görüntüsü ve telefondan cihaz sayfası** insan gözüyle bir kez kontrol edildi (ekran çalışıyor); veri toplama ve test sekmeleri gerçek cihazda denenmedi.
7. Seri çıkışta hata ayıklama satırları duruyor (`[i2c]`, `[sensor]`, `[wifi] tarama`). İş bitince kaldırılabilir.

## Yeni bilgisayarda kurulum için gereken gizli dosyalar

Depoda **yoktur**, elle oluşturulmalı:

- `firmware/kargo_tanigi/gizli.h` ← `gizli.ornek.h` kopyalanıp WiFi adı/şifresi ve `MQTT_HOST` yazılır.
- `server/.env` ← `.env.example` kopyalanıp `GEMINI_API_KEY` yazılır.

## Karşılaşılan tuzaklar

- ESP32 yalnızca **2,4 GHz** görür. Ev ağı 5 GHz'di; telefon hotspot'u da varsayılan olarak 5 GHz açıldı, banda elle 2,4 GHz denmesi gerekti.
- Hotspot her açılışta bilgisayara farklı IP verebilir; `MQTT_HOST` güncellenip yazılım yeniden yüklenmeli. Kayıtlar o sırada cihazda birikir, kaybolmaz.
- MQTT sunucusu `0.0.0.0`'da dinlemeli (yalnızca `127.0.0.1` ise cihaz ulaşamaz).
- Seri portu açmak kartı yeniden başlatır; her yeniden başlama raporda "güç kesintisi" olarak görünür. Deneme kayıtları puanı düşürür; temiz ölçüm için önce yeni yolculuk başlatın.
- Arduino IDE'de Partition Scheme **No OTA (2MB APP/2MB SPIFFS)** seçilmeli.

## Sıradaki adımlar

1. Işık sensörü potunu ayarla, kabloları sabitle, kutuya yerleştir (sensör merkeze yakın).
2. Cihaz sayfasından veri topla (README bölüm 3), `tools/veri_indir.py` ile indir, Edge Impulse'ta eğit, kütüphaneyi ekleyip `USE_EDGE_IMPULSE 1` ile derle.
3. Ayrı günde test verisi topla, `tools/degerlendir.py` ile yapay zekâ ve eşik yöntemini karşılaştır.
4. Gemini'yi tekrar dene; Telegram ve Blynk token'larını ekle.
5. Gerçek kargo denemesi.
