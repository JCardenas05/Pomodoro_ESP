import os
from dotenv import load_dotenv

load_dotenv()

class Config:
    """Configuración base de la aplicación."""

    ENVIRONMENT: str = os.getenv("ENVIRONMENT", "development")
    DEBUG: bool = os.getenv("DEBUG", "false").lower() in ("1", "true", "yes")
    # Token compartido con el dispositivo para escribir en Notion (PATCH /tasks/{id} y "upd" por
    # WebSocket). Sin él, la API solo lee. Generar con: python -c "import secrets; print(secrets.token_urlsafe(32))"
    DEVICE_TOKEN: str | None = os.getenv("DEVICE_TOKEN") or None

    class Notion:
        TOKEN: str = os.getenv("NOTION_TOKEN")
        DB_ID: str = os.getenv("NOTION_DB_ID")

        @staticmethod
        def validate():
            if not Config.Notion.TOKEN or not Config.Notion.DB_ID:
                raise EnvironmentError("Faltan variables de entorno de Notion.")

Config.Notion.validate()
