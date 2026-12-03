from datetime import datetime
from typing import Optional

from pydantic import BaseModel, ConfigDict, Field, field_validator


class Task(BaseModel):
    name: str
    estado: Optional[str]
    prioridad: Optional[str]


class TaskUpdate(BaseModel):
    """Cambios desde el dispositivo (PATCH /tasks/{id} y mensaje "upd" del WebSocket).
    Solo se aplican los campos presentes; "rem": null borra el recordatorio."""
    model_config = ConfigDict(extra="forbid")

    done: Optional[bool] = None                              # true = marcar Completada
    cmp: Optional[int] = Field(None, ge=0, le=255)           # pomodoros completados (absoluto)
    rem: Optional[str] = None                                # recordatorio ISO 8601, o null

    @field_validator("rem")
    @classmethod
    def _iso_datetime(cls, value: Optional[str]) -> Optional[str]:
        if value is None:
            return value
        try:
            datetime.fromisoformat(value.replace("Z", "+00:00"))
        except ValueError as e:
            raise ValueError("rem debe ser una fecha ISO 8601, p. ej. 2026-12-03T15:40:00-05:00") from e
        return value


class ResumeTasks(BaseModel):
    tp: int # total_pomodoros
    cp: int # completed_pomodoros
    tt: int # total_tasks
    ct: int # completed_tasks
    t3: list[dict]
