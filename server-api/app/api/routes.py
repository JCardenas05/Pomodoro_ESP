#--API Routes--#
import json
import logging
import secrets

from fastapi import APIRouter, Depends, Header, HTTPException, Query, Request, WebSocket, WebSocketDisconnect
from pydantic import ValidationError

from app.core.config import Config
from app.core.ws_manager import ConnectionManager
from app.models.tasks import TaskUpdate
from app.services.notion import UNSET, InvalidUpdate, Notion, NotionError, TaskNotFound

log = logging.getLogger(__name__)

manager = ConnectionManager()
router = APIRouter()
notion = Notion()


# ---------------------------------------------------------------- Autenticación de escritura

def _token_ok(authorization: str | None) -> bool:
    """Cabecera "Authorization: Bearer <DEVICE_TOKEN>". Sin DEVICE_TOKEN configurado no se
    acepta ninguna escritura."""
    expected = Config.DEVICE_TOKEN
    if not expected or not authorization:
        return False
    scheme, _, value = authorization.partition(" ")
    return scheme.lower() == "bearer" and secrets.compare_digest(value.strip(), expected)


def require_device_token(authorization: str | None = Header(None)):
    if not Config.DEVICE_TOKEN:
        raise HTTPException(503, "Escritura deshabilitada: falta DEVICE_TOKEN en el servidor")
    if not _token_ok(authorization):
        raise HTTPException(401, "Token inválido")


async def _apply_update(task_id: str, update: TaskUpdate) -> dict:
    """Escribe en Notion y difunde la lista nueva a todos los dispositivos."""
    rem = update.rem if "rem" in update.model_fields_set else UNSET
    task = await notion.update_task(task_id, done=update.done, cmp=update.cmp, rem=rem)
    await manager.broadcast(notion.pending_tasks())
    return task


# ---------------------------------------------------------------- HTTP

@router.get("/tasks")
async def read_tareas():
    flag = await notion.get_tasks_api()
    if flag:
        await manager.broadcast(notion.pending_tasks())
    return {"status": "ok", "flag": flag}


@router.patch("/tasks/{task_id}", dependencies=[Depends(require_device_token)])
async def patch_task(task_id: str, update: TaskUpdate):
    """Marca hecha, fija pomodoros completados o el recordatorio de una tarea."""
    try:
        return await _apply_update(task_id, update)
    except TaskNotFound:
        raise HTTPException(404, "La tarea no existe en la base de Notion")
    except InvalidUpdate as e:
        raise HTTPException(422, str(e))
    except NotionError as e:
        raise HTTPException(502, str(e))


@router.get("/conections")
def get_conections():
    return list(manager.active_connections.keys())


@router.post("/notion-webhook")
async def notion_webhook(request: Request, type_from_query: str = Query(None, alias="type")):
    log.info("Notion webhook: %s", type_from_query)
    flag = await notion.get_tasks_api()
    if flag:
        await manager.broadcast(notion.pending_tasks())   # igual que /ws: solo pendientes
    return {"status": "ok"}


@router.get("/summary-tasks", response_model=dict)
async def summary_tasks():
    await notion.get_tasks_api()
    summary_data = Notion.summary()
    return summary_data.model_dump()


# ---------------------------------------------------------------- WebSocket

async def _handle_ws_message(websocket: WebSocket, text: str, can_write: bool):
    """Mensajes del dispositivo. "upd" aplica un cambio y responde con un "ack":
       → {"t": "upd", "id": "...", "rev": 3, "done": true, "cmp": 2, "rem": "...ISO..."|null}
       ← {"t": "ack", "id": "...", "rev": 3, "ok": true}
       ← {"t": "ack", "id": "...", "rev": 3, "ok": false, "err": "not_found"|"invalid"|"unauthorized"|"notion"}
    Tras un "ack" correcto llega la lista de pendientes actualizada (a todos los clientes)."""
    try:
        msg = json.loads(text)
    except ValueError:
        log.info("WS: %s", text[:80])            # saludo u otro texto
        return
    if not isinstance(msg, dict) or msg.get("t") != "upd":
        return

    task_id = str(msg.get("id") or "")
    ack = {"t": "ack", "id": task_id, "rev": msg.get("rev"), "ok": False}

    if not can_write:
        ack["err"] = "unauthorized"
        await websocket.send_text(json.dumps(ack))
        return
    try:
        update = TaskUpdate.model_validate({k: msg[k] for k in ("done", "cmp", "rem") if k in msg})
    except ValidationError:
        ack["err"] = "invalid"
        await websocket.send_text(json.dumps(ack))
        return

    try:
        rem = update.rem if "rem" in update.model_fields_set else UNSET
        await notion.update_task(task_id, done=update.done, cmp=update.cmp, rem=rem)
        ack["ok"] = True
    except TaskNotFound:
        ack["err"] = "not_found"
    except InvalidUpdate as e:
        log.error("WS: Notion rechazó el cambio de %s: %s", task_id, e)
        ack["err"] = "invalid"
    except NotionError as e:
        log.error("WS: no se pudo actualizar %s: %s", task_id, e)
        ack["err"] = "notion"
    await websocket.send_text(json.dumps(ack))
    if ack["ok"]:
        await manager.broadcast(notion.pending_tasks())


@router.websocket("/ws")
async def websocket_endpoint(websocket: WebSocket):
    client_id = await manager.connect(websocket)
    can_write = _token_ok(websocket.headers.get("authorization"))
    log.info("WS: cliente %s conectado%s", client_id, " (con escritura)" if can_write else "")
    try:
        await notion.ensure_loaded()
        if notion.loaded:   # siempre, aunque esté vacía: el dispositivo debe saber que no hay pendientes
            await websocket.send_text(json.dumps(notion.pending_tasks(), ensure_ascii=False))
        while True:
            text = await websocket.receive_text()
            await _handle_ws_message(websocket, text, can_write)
    except WebSocketDisconnect:
        log.info("WS: cliente %s desconectado", client_id)
    finally:
        manager.disconnect(client_id)
