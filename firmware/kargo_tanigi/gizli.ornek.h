// Bu dosyayi "gizli.h" adiyla kopyalayip doldurun. gizli.h depoya eklenmez.
#pragma once
// Bilinen aglar (yalnizca 2,4 GHz!). Birden fazla yazilabilir:
//   #define WIFI_NETS { "ag1", "sifre1" }, { "ag2", "sifre2" },
#define WIFI_NETS { "TELEFON_HOTSPOT_ADI", "hotspot_sifresi" },
// Sunucunun (MQTT) calistigi bilgisayarin ayni agdaki IP adresi
#define MQTT_HOST "192.168.1.100"
