"""Pruebas de la API con Notion simulado (no toca la base real).

    pip install -r requirements.txt pytest httpx
    python -m pytest tests -q
"""
import copy
import json
import os

# Antes de importar la app: Config valida estas variables al cargarse
os.environ["NOTION_TOKEN"] = "test-notion-token"
os.environ["NOTION_DB_ID"] = "test-db"
os.environ["DEVICE_TOKEN"] = "test-device-token"

import pytest
from fastapi.testclient import TestClient

from app.core.config import Config
from app.main import app
from app.services import notion as notion_mod
from app.services.notion import Notion

AUTH = {"Authorization": "Bearer test-device-token"}
ID_A = "11111111-1111-1111-1111-111111111111"
ID_B = "22222222-2222-2222-2222-222222222222"


def page(page_id, title, estado="Por hacer", cmp=0, fecha=None, rem=None, pom=None):
    props = {
        "Tarea": {"title": [{"plain_text": title, "text": {"content": title}}]},
        "Estado": {"status": {"name": estado}},
        "Prioridad": {"select": {"name": "Alta"}},
        "Pomodoros Estimados": {"number": 2},
        "Pomodoros Completados": {"number": cmp},
        "Fecha Límite": {"date": {"start": fecha} if fecha else None},
        "Categoría": {"select": {"name": "Trabajo"}},
    }
    if rem is not None or pom is not None:
        props["Recordatorio"] = {"date": {"start": rem} if rem else None}
        props["Usa Pomodoro"] = {"checkbox": bool(pom)}
    return {"id": page_id, "properties": props}


class FakeResponse:
    def __init__(self, status, data):
        self.status_code = status
        self._data = data
        self.text = json.dumps(data)
        self.ok = status == 200

    def json(self):
        return self._data


class FakeNotion:
    """Sustituye requests.post / requests.patch dentro de app.services.notion."""

    def __init__(self):
        self.pages = {
            ID_A: page(ID_A, "Revisar cotización", fecha="2026-12-05T15:00:00.000-05:00",
                       rem=None, pom=True),
            ID_B: page(ID_B, "Lavar ropa", fecha="2026-12-04"),
        }
        self.patches = []
        self.fail = False
        self.missing_props = set()

    def post(self, url, headers=None, json=None, timeout=None):
        if self.fail:
            return FakeResponse(500, {"message": "boom"})
        return FakeResponse(200, {"results": copy.deepcopy(list(self.pages.values())), "has_more": False})

    def patch(self, url, headers=None, json=None, timeout=None):
        page_id = url.rsplit("/", 1)[-1]
        if self.fail:
            return FakeResponse(500, {"message": "boom"})
        if page_id not in self.pages:
            return FakeResponse(404, {"message": "not found"})
        if self.missing_props & set(json["properties"]):
            return FakeResponse(400, {"code": "validation_error", "message": "Recordatorio is not a property that exists."})
        self.patches.append((page_id, json["properties"]))
        props = self.pages[page_id]["properties"]
        for name, value in json["properties"].items():
            if name == "Estado":
                props[name] = {"status": value["status"]}
            else:
                props[name] = value
        return FakeResponse(200, copy.deepcopy(self.pages[page_id]))


@pytest.fixture()
def fake(monkeypatch):
    f = FakeNotion()
    monkeypatch.setattr(notion_mod.requests, "post", f.post)
    monkeypatch.setattr(notion_mod.requests, "patch", f.patch)
    Notion.current_tasks = []
    Notion.loaded = False
    monkeypatch.setattr(Config, "DEVICE_TOKEN", "test-device-token")
    return f


@pytest.fixture()
def client(fake):
    with TestClient(app) as c:
        yield c


def ids(tasks):
    return {t["id"] for t in tasks}


# ------------------------------------------------------------------ lectura

def test_ws_sends_pending_on_connect_after_restart(client, fake):
    # Caché vacía (servidor recién iniciado): /ws debe consultar Notion y enviar la lista
    with client.websocket_connect("/ws") as ws:
        tasks = ws.receive_json()
    assert ids(tasks) == {ID_A, ID_B}
    a = next(t for t in tasks if t["id"] == ID_A)
    assert a["tsk"] == "Revisar cotización"          # tildes intactas
    assert a["dl"] == "2026-12-05T15:00:00.000-05:00"  # con desfase, lo convierte el firmware
    assert a["pom"] == 1 and a["rem"] is None
    b = next(t for t in tasks if t["id"] == ID_B)
    assert b["pom"] == 0 and b["rem"] is None        # base sin las propiedades nuevas


def test_ws_sends_empty_list(client, fake):
    fake.pages = {}
    with client.websocket_connect("/ws") as ws:
        assert ws.receive_json() == []


def test_webhook_broadcasts_only_pending(client, fake):
    with client.websocket_connect("/ws") as ws:
        ws.receive_json()
        fake.pages[ID_B]["properties"]["Estado"] = {"status": {"name": "Completada"}}
        assert client.post("/notion-webhook?type=test").status_code == 200
        assert ids(ws.receive_json()) == {ID_A}


def test_notion_error_does_not_broadcast(client, fake):
    client.get("/tasks")
    fake.fail = True
    assert client.get("/tasks").json()["flag"] is False


# ------------------------------------------------------------------ escritura HTTP

def test_patch_requires_token(client, fake):
    assert client.patch(f"/tasks/{ID_A}", json={"done": True}).status_code == 401
    bad = {"Authorization": "Bearer otro"}
    assert client.patch(f"/tasks/{ID_A}", json={"done": True}, headers=bad).status_code == 401
    assert fake.patches == []


def test_patch_disabled_without_server_token(client, fake, monkeypatch):
    monkeypatch.setattr(Config, "DEVICE_TOKEN", None)
    assert client.patch(f"/tasks/{ID_A}", json={"done": True}, headers=AUTH).status_code == 503


def test_patch_done_cmp_rem(client, fake):
    client.get("/tasks")
    r = client.patch(f"/tasks/{ID_A}", headers=AUTH,
                     json={"cmp": 3, "rem": "2026-12-05T20:10:00Z"})
    assert r.status_code == 200, r.text
    assert r.json()["cmp"] == 3 and r.json()["rem"] == "2026-12-05T20:10:00Z"
    assert fake.patches[-1][1] == {"Pomodoros Completados": {"number": 3},
                                   "Recordatorio": {"date": {"start": "2026-12-05T20:10:00Z"}}}

    r = client.patch(f"/tasks/{ID_A}", headers=AUTH, json={"rem": None})
    assert fake.patches[-1][1] == {"Recordatorio": {"date": None}}

    r = client.patch(f"/tasks/{ID_A}", headers=AUTH, json={"done": True})
    assert r.status_code == 200
    assert fake.patches[-1][1] == {"Estado": {"status": {"name": "Completada"}}}
    assert ID_A not in ids(Notion.pending_tasks())


def test_patch_validation(client, fake):
    client.get("/tasks")
    assert client.patch(f"/tasks/{ID_A}", headers=AUTH, json={"cmp": -1}).status_code == 422
    assert client.patch(f"/tasks/{ID_A}", headers=AUTH, json={"rem": "mañana"}).status_code == 422
    assert client.patch(f"/tasks/{ID_A}", headers=AUTH, json={"titulo": "x"}).status_code == 422
    assert fake.patches == []


def test_patch_unknown_task_is_404_and_not_sent_to_notion(client, fake):
    client.get("/tasks")
    r = client.patch("/tasks/99999999-9999-9999-9999-999999999999", headers=AUTH, json={"done": True})
    assert r.status_code == 404
    assert fake.patches == []


def test_patch_notion_failure_is_502(client, fake):
    client.get("/tasks")
    fake.fail = True
    assert client.patch(f"/tasks/{ID_A}", headers=AUTH, json={"done": True}).status_code == 502


# ------------------------------------------------------------------ escritura por WebSocket

def test_ws_update_ack_and_broadcast(client, fake):
    with client.websocket_connect("/ws", headers=AUTH) as ws:
        ws.receive_json()
        ws.send_text("ESP32_CLIENT")                  # saludo: se ignora
        ws.send_text(json.dumps({"t": "upd", "id": ID_B, "rev": 7, "done": True, "cmp": 1}))
        assert ws.receive_json() == {"t": "ack", "id": ID_B, "rev": 7, "ok": True}
        assert ids(ws.receive_json()) == {ID_A}       # lista nueva sin la completada
    assert fake.patches[-1][1]["Estado"] == {"status": {"name": "Completada"}}


def test_ws_update_without_token_is_rejected(client, fake):
    with client.websocket_connect("/ws") as ws:
        ws.receive_json()
        ws.send_text(json.dumps({"t": "upd", "id": ID_B, "rev": 1, "done": True}))
        ack = ws.receive_json()
    assert ack["ok"] is False and ack["err"] == "unauthorized"
    assert fake.patches == []


def test_ws_update_errors(client, fake):
    with client.websocket_connect("/ws", headers=AUTH) as ws:
        ws.receive_json()
        ws.send_text(json.dumps({"t": "upd", "id": "nope", "rev": 1, "done": True}))
        assert ws.receive_json()["err"] == "not_found"
        ws.send_text(json.dumps({"t": "upd", "id": ID_A, "rev": 2, "cmp": "x"}))
        assert ws.receive_json()["err"] == "invalid"
        fake.fail = True
        ws.send_text(json.dumps({"t": "upd", "id": ID_A, "rev": 3, "done": True}))
        assert ws.receive_json()["err"] == "notion"


def test_missing_notion_property_is_permanent_error(client, fake):
    # Base sin la propiedad "Recordatorio": reintentar no sirve, el dispositivo debe descartarlo
    fake.missing_props = {"Recordatorio"}
    client.get("/tasks")
    r = client.patch(f"/tasks/{ID_A}", headers=AUTH, json={"rem": "2026-12-05T20:10:00Z"})
    assert r.status_code == 422
    with client.websocket_connect("/ws", headers=AUTH) as ws:
        ws.receive_json()
        ws.send_text(json.dumps({"t": "upd", "id": ID_A, "rev": 1, "rem": "2026-12-05T20:10:00Z"}))
        assert ws.receive_json()["err"] == "invalid"


def test_summary(client, fake):
    r = client.get("/summary-tasks")
    assert r.status_code == 200
    assert r.json()["tt"] == 2 and r.json()["tp"] == 4
