import os
from pathlib import Path
from dotenv import load_dotenv

load_dotenv(Path(__file__).resolve().parent.parent / ".env")


def _e(ad: str, varsayilan: str = "") -> str:
    return os.environ.get(ad, varsayilan).strip()


GEMINI_API_KEY = _e("GEMINI_API_KEY")
GEMINI_MODEL = _e("GEMINI_MODEL", "gemini-4-hydrogen")
GEMINI_THINKING_LEVEL = _e("GEMINI_THINKING_LEVEL")
GEMINI_FALLBACK_MODEL = _e("GEMINI_FALLBACK_MODEL", "gemini-flash-latest")
MQTT_HOST = _e("MQTT_HOST", "localhost")
MQTT_PORT = int(_e("MQTT_PORT", "1883") or 1883)
MQTT_USER = _e("MQTT_USER")
MQTT_PASS = _e("MQTT_PASS")
DB_PATH = _e("DB_PATH", "kargo.db")
TELEGRAM_BOT_TOKEN = _e("TELEGRAM_BOT_TOKEN")
TELEGRAM_CHAT_ID = _e("TELEGRAM_CHAT_ID")
BLYNK_TOKEN = _e("BLYNK_TOKEN")
BLYNK_HOST = _e("BLYNK_HOST", "blynk.cloud")
