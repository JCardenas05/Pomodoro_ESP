#--Notion Service--#
import asyncio
import logging
from collections import Counter
from enum import Enum, auto

import requests

from app.core.config import Config
from app.models.tasks import ResumeTasks
from app.tools.encoding import Encoder, StatusNum, CategoryNum

log = logging.getLogger(__name__)

NOTION_API = "https://api.notion.com/v1"
NOTION_VERSION = "2022-06-28"
PAGE_SIZE = 50
MAX_PAGES = 4                 # hasta 200 tareas por consulta
REQUEST_TIMEOUT_S = 15
STATUS_DONE = "Completada"    # opción del campo Estado que significa hecha


class Property(Enum):
    NAME = "Tarea"
    ESTADO = "Estado"
    PRIORIDAD = "Prioridad"
    ESTIMADOS = "Pomodoros Estimados"
    COMPLETADOS = "Pomodoros Completados"
    FECHA_LIM = "Fecha Límite"
    CATEGORIA = "Categoría"
    RECORDATORIO = "Recordatorio"       # fecha con hora (opcional en la base)
    USA_POMODORO = "Usa Pomodoro"       # checkbox (opcional en la base)


class SortMethods(Enum):
    EXCLUDE_DONE = auto()
    NONE = auto()


class NotionError(Exception):
    """Fallo al hablar con Notion (red, permisos, validación)."""


class TaskNotFound(NotionError):
    """La tarea no existe en la base de datos configurada."""


class InvalidUpdate(NotionError):
    """Notion rechazó el cambio (400): p. ej. falta la propiedad "Recordatorio" en la base.
    Reintentar no sirve."""


UNSET = object()   # para distinguir "no cambiar" de "borrar" (None) en update_task


def _prop_value(props: dict, prop: Property, key: str):
    """Valor de una propiedad de Notion, o None si falta o está vacía."""
    return (props.get(prop.value) or {}).get(key)


def _headers() -> dict:
    return {
        "Authorization": f"Bearer {Config.Notion.TOKEN}",
        "Notion-Version": NOTION_VERSION,
        "Content-Type": "application/json",
    }


def _parse_page(item: dict) -> dict:
    """Página de Notion -> tarea con las claves cortas que entiende el firmware."""
    props = item.get("properties", {})
    name_list = _prop_value(props, Property.NAME, "title") or []
    name = "".join(part.get("plain_text", "") for part in name_list) or None

    # Notion devuelve null (no {}) en los campos vacíos: cada acceso cae a un valor por defecto
    estado_raw = (_prop_value(props, Property.ESTADO, "status") or {}).get("name") or ""
    prioridad_raw = (_prop_value(props, Property.PRIORIDAD, "select") or {}).get("name") or ""
    estimados = _prop_value(props, Property.ESTIMADOS, "number") or 0
    completados = _prop_value(props, Property.COMPLETADOS, "number") or 0
    fecha_val = (_prop_value(props, Property.FECHA_LIM, "date") or {}).get("start")
    recordatorio = (_prop_value(props, Property.RECORDATORIO, "date") or {}).get("start")
    usa_pomodoro = bool(_prop_value(props, Property.USA_POMODORO, "checkbox"))

    categoria_prop = props.get(Property.CATEGORIA.value) or {}
    if "multi_select" in categoria_prop:
        categorias_raw = [cat.get("name") for cat in (categoria_prop.get("multi_select") or [])]
    elif "select" in categoria_prop:
        categorias_raw = [(categoria_prop.get("select") or {}).get("name")]
    else:
        categorias_raw = []
    categorias = [Encoder.category_encode(cat) for cat in categorias_raw if cat]

    return {
        "id": str(item.get("id")),                          # id de la página
        "tsk": name,                                        # tarea (UTF-8, con tildes)
        "sts": Encoder.status_encode(estado_raw),           # estado
        "pri": Encoder.priority_encode(prioridad_raw),      # prioridad
        "est": estimados,                                   # pomodoros estimados
        "cmp": completados,                                 # pomodoros completados
        "dl": fecha_val,                                    # fecha límite (ISO 8601, con desfase si tiene hora)
        "cat": categorias[0] if categorias else CategoryNum.na.value,   # categoría
        "rem": recordatorio,                                # recordatorio (ISO 8601) o null
        "pom": 1 if usa_pomodoro else 0,                    # usa pomodoro
    }


def _query_all() -> list[dict]:
    """Consulta la base completa (paginando). Bloqueante: llamar en un hilo."""
    url = f"{NOTION_API}/databases/{Config.Notion.DB_ID}/query"
    results, cursor = [], None
    for _ in range(MAX_PAGES):
        body = {"page_size": PAGE_SIZE}
        if cursor:
            body["start_cursor"] = cursor
        try:
            response = requests.post(url, headers=_headers(), json=body, timeout=REQUEST_TIMEOUT_S)
        except requests.RequestException as e:
            raise NotionError(f"Sin conexión con Notion: {e}") from e
        if response.status_code != 200:
            raise NotionError(f"Notion respondió {response.status_code}: {response.text[:300]}")
        data = response.json()
        results.extend(data.get("results", []))
        if not data.get("has_more"):
            break
        cursor = data.get("next_cursor")
    return results


def _patch_page(page_id: str, properties: dict) -> dict:
    """Actualiza propiedades de una página. Bloqueante: llamar en un hilo."""
    try:
        response = requests.patch(f"{NOTION_API}/pages/{page_id}", headers=_headers(),
                                  json={"properties": properties}, timeout=REQUEST_TIMEOUT_S)
    except requests.RequestException as e:
        raise NotionError(f"Sin conexión con Notion: {e}") from e
    if response.status_code == 404:
        raise TaskNotFound(page_id)
    if response.status_code == 400:
        raise InvalidUpdate(f"Notion rechazó el cambio: {response.text[:300]}")
    if response.status_code != 200:
        raise NotionError(f"Notion respondió {response.status_code}: {response.text[:300]}")
    return response.json()


class Notion:
    current_tasks: list[dict] = []
    loaded = False

    @classmethod
    async def get_tasks_api(cls) -> bool:
        """Relee la base. Devuelve True si las tareas cambiaron (False también si Notion falló)."""
        try:
            results = await asyncio.to_thread(_query_all)
        except NotionError as e:
            log.error("No se pudieron leer las tareas: %s", e)
            return False

        tasks = [_parse_page(item) for item in results]
        cls.loaded = True
        if tasks != cls.current_tasks:
            cls.current_tasks = tasks
            return True
        return False

    @classmethod
    async def ensure_loaded(cls):
        """Tras reiniciar el servidor la caché está vacía: la primera conexión la llena."""
        if not cls.loaded:
            await cls.get_tasks_api()

    @classmethod
    def find(cls, task_id: str) -> dict | None:
        return next((t for t in cls.current_tasks if t["id"] == task_id), None)

    @classmethod
    async def update_task(cls, task_id: str, done: bool | None = None, cmp: int | None = None,
                          rem=UNSET) -> dict:
        """Escribe en Notion los cambios hechos en el dispositivo y actualiza la caché.

        done=True marca la tarea como Completada; cmp fija los pomodoros completados (valor
        absoluto: reintentar no suma dos veces); rem fija el recordatorio (ISO 8601) o lo borra
        con None. Lanza TaskNotFound si la tarea no es de la base y NotionError si Notion falla.
        """
        # Solo páginas de la base configurada: la integración podría ver otras páginas
        if not cls.find(task_id):
            await cls.get_tasks_api()
            if not cls.find(task_id):
                raise TaskNotFound(task_id)

        properties = {}
        if done:
            properties[Property.ESTADO.value] = {"status": {"name": STATUS_DONE}}
        if cmp is not None:
            properties[Property.COMPLETADOS.value] = {"number": cmp}
        if rem is not UNSET:
            properties[Property.RECORDATORIO.value] = {"date": {"start": rem} if rem else None}
        if not properties:
            return cls.find(task_id)

        page = await asyncio.to_thread(_patch_page, task_id, properties)
        updated = _parse_page(page)
        # Se actualiza la caché con la respuesta de Notion en lugar de volver a consultar:
        # una consulta justo después del PATCH puede devolver todavía el valor viejo.
        cls.current_tasks = [updated if t["id"] == task_id else t for t in cls.current_tasks]
        log.info("Tarea %s actualizada: %s", task_id, ", ".join(properties))
        return updated

    @classmethod
    def pending_tasks(cls) -> list[dict]:
        """Lo que se envía al dispositivo: tareas sin completar, por prioridad."""
        return cls.get_task(sort=SortMethods.EXCLUDE_DONE)

    @classmethod
    def get_task(cls, limit: int = None, offset: int = 0, sort: SortMethods = SortMethods.NONE):
        tasks = cls.current_tasks[offset:]
        if limit:
            tasks = tasks[:limit]
        tasks = list(tasks)
        match sort:
            case SortMethods.EXCLUDE_DONE:
                tasks = [tk for tk in tasks if tk["sts"] != StatusNum.completada.value]
                tasks.sort(key=lambda tk: tk["pri"] or 99)   # sin prioridad al final
        return tasks

    @classmethod
    def summary(cls) -> ResumeTasks:
        total_tasks = len(cls.current_tasks)
        completed_tasks = sum(1 for task in cls.current_tasks if task.get("sts") == StatusNum.completada.value)
        total_pomodoros = sum(task.get("est") or 0 for task in cls.current_tasks)
        completed_pomodoros = sum(task.get("cmp") or 0 for task in cls.current_tasks)

        pending = cls.get_task(sort=SortMethods.EXCLUDE_DONE)
        top_3_cat = Counter(task["cat"] for task in pending).most_common(3)
        top_3_cat = [{"k": cat, "v": count} for cat, count in top_3_cat]

        return ResumeTasks(
            tp=total_pomodoros,
            cp=completed_pomodoros,
            tt=total_tasks,
            ct=completed_tasks,
            t3=top_3_cat,
        )
