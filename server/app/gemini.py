"""Gemini API istemcisi (rapor asistani).

Dogrudan REST kullanilir; ek kutuphane gerekmez. Anahtarinizla hangi modellerin
kullanilabildigini gormek icin:   python -m app.gemini
"""
import asyncio

import httpx

from . import config

TABAN = "https://generativelanguage.googleapis.com/v1beta"


class GeminiHatasi(Exception):
    pass


def _baslik() -> dict:
    return {"x-goog-api-key": config.GEMINI_API_KEY, "Content-Type": "application/json"}


async def modeller() -> list[str]:
    async with httpx.AsyncClient(timeout=20) as c:
        r = await c.get(f"{TABAN}/models", headers=_baslik(), params={"pageSize": 200})
        r.raise_for_status()
        return [m["name"].removeprefix("models/") for m in r.json().get("models", [])
                if "generateContent" in m.get("supportedGenerationMethods", [])]


async def uret(sistem: str, metin: str) -> str:
    if not config.GEMINI_API_KEY:
        raise GeminiHatasi("GEMINI_API_KEY tanımlı değil (.env dosyasına yazın).")
    govde = {
        "systemInstruction": {"parts": [{"text": sistem}]},
        "contents": [{"role": "user", "parts": [{"text": metin}]}],
        "generationConfig": {"temperature": 0.3},
    }
    if config.GEMINI_THINKING_LEVEL:
        govde["generationConfig"]["thinkingConfig"] = {"thinkingLevel": config.GEMINI_THINKING_LEVEL}
    # Yogunluk (503/429) gecicidir: ayni modeli 3 kez dene, olmazsa yedek modele gec
    adaylar = [config.GEMINI_MODEL] * 3
    if config.GEMINI_FALLBACK_MODEL and config.GEMINI_FALLBACK_MODEL != config.GEMINI_MODEL:
        adaylar.append(config.GEMINI_FALLBACK_MODEL)
    async with httpx.AsyncClient(timeout=60) as c:
        for deneme, model in enumerate(adaylar):
            url = f"{TABAN}/models/{model}:generateContent"
            r = await c.post(url, headers=_baslik(), json=govde)
            if r.status_code == 400 and "thinkingConfig" in govde["generationConfig"]:
                # Model dusunme duzeyi ayarini desteklemiyor: ayarsiz tekrar dene
                del govde["generationConfig"]["thinkingConfig"]
                r = await c.post(url, headers=_baslik(), json=govde)
            if r.status_code not in (429, 500, 503):
                break
            if deneme < len(adaylar) - 1:
                await asyncio.sleep(2 + 3 * deneme)
    if r.status_code == 404:
        raise GeminiHatasi(f"'{config.GEMINI_MODEL}' adlı model bulunamadı. Kullanılabilir modeller için "
                           f"'python -m app.gemini' çalıştırıp .env içindeki GEMINI_MODEL değerini düzeltin.")
    if r.status_code != 200:
        try:
            mesaj = r.json()["error"]["message"]
        except Exception:
            mesaj = r.text[:300]
        raise GeminiHatasi(f"Gemini hatası ({r.status_code}): {mesaj}")
    try:
        parcalar = r.json()["candidates"][0]["content"]["parts"]
        return "".join(p.get("text", "") for p in parcalar if not p.get("thought")).strip()
    except (KeyError, IndexError):
        raise GeminiHatasi("Gemini boş yanıt döndürdü.")


if __name__ == "__main__":
    async def _ana():
        print("Seçili model:", config.GEMINI_MODEL)
        try:
            liste = await modeller()
            print("generateContent destekleyen modeller:")
            for m in liste:
                print("  ", m, "  <-- seçili" if m == config.GEMINI_MODEL else "")
        except Exception as e:
            print("Model listesi alınamadı:", e)
        try:
            print("Deneme yanıtı:", await uret("Kısa yanıt ver.", "Tek kelimeyle 'merhaba' de."))
        except GeminiHatasi as e:
            print(e)

    asyncio.run(_ana())
