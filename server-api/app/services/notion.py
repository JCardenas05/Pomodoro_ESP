#--Notion Service--#
import requests
from app.core.config import Config
from app.tools.encoding import Encoder, StatusNum, CategoryNum
from app.tools.str_tools import normalize_text
from enum import Enum, auto
from app.models.tasks import ResumeTasks
from collections import Counter

class Property(Enum):
    NAME = "Tarea"
    ESTADO = "Estado"
    PRIORIDAD = "Prioridad"
    ESTIMADOS = "Pomodoros Estimados"
    COMPLETADOS = "Pomodoros Completados"
    FECHA_LIM = "Fecha Límite"
    CATEGORIA = "Categoría"

def _prop_value(props: dict, prop: Property, key: str):
    """Valor de una propiedad de Notion, o None si falta o está vacía."""
    return (props.get(prop.value) or {}).get(key)

class SortMethods(Enum):
    EXCLUDE_DONE = auto()
    NONE = auto()

class Notion:
    current_tasks = []

    @classmethod
    async def get_tasks_api(cls):
        url = f"https://api.notion.com/v1/databases/{Config.Notion.DB_ID}/query"
        headers = {
            "Authorization": f"Bearer {Config.Notion.TOKEN}",
            "Notion-Version": "2022-06-28",
            "Content-Type": "application/json"
        }

        response = requests.post(url, headers=headers, json={"page_size": 50})
        if response.status_code != 200:
            return {"error": response.text}

        results = response.json().get("results", [])
        tasks = []

        for item in results:
            id = item.get("id")
            props = item.get("properties", {})
            name_list = props.get(Property.NAME.value, {}).get("title", [])
            name = name_list[0]["text"]["content"] if name_list else None

            # Notion devuelve null (no {}) en los campos vacíos: cada acceso cae a un valor por defecto
            estado_raw = (_prop_value(props, Property.ESTADO, "status") or {}).get("name") or ""
            prioridad_raw = (_prop_value(props, Property.PRIORIDAD, "select") or {}).get("name") or ""
            estimados = _prop_value(props, Property.ESTIMADOS, "number") or 0
            completados = _prop_value(props, Property.COMPLETADOS, "number") or 0
            fecha_val = (_prop_value(props, Property.FECHA_LIM, "date") or {}).get("start")

            categoria_prop = props.get(Property.CATEGORIA.value) or {}
            if "multi_select" in categoria_prop:
                categorias_raw = [cat.get("name") for cat in (categoria_prop.get("multi_select") or [])]
            elif "select" in categoria_prop:
                categorias_raw = [(categoria_prop.get("select") or {}).get("name")]
            else:
                categorias_raw = []

            estado = Encoder.status_encode(estado_raw)
            prioridad = Encoder.priority_encode(prioridad_raw)
            categorias = [Encoder.category_encode(cat) for cat in categorias_raw if cat]
            if not categorias:
                categorias = [CategoryNum.na.value]  # sin categoría -> "NA" en el dispositivo

            tasks.append({
                "id": str(id), #id
                "tsk": normalize_text(name), #tarea
                "sts": normalize_text(estado), #estado
                "pri": normalize_text(prioridad), #prioridad
                "est": normalize_text(estimados), #estimados
                "cmp": normalize_text(completados), #completados
                "dl": normalize_text(fecha_val), #fecha limite
                "cat": normalize_text(categorias[0]) #categorias
            })
        
        print("Len stringified tasks:", len(str(tasks)))

        if tasks != cls.current_tasks:
            cls.current_tasks = tasks.copy()
            return True
        return False
    
    @classmethod
    def get_task(cls, limit: int=None, offset: int=0, sort: SortMethods=SortMethods.NONE):
        tasks = []
        tasks=cls.current_tasks[:limit] if limit else cls.current_tasks.copy()
        tasks=tasks[offset:offset+limit] if offset else tasks
        match sort:
            case SortMethods.EXCLUDE_DONE:
                print("Aplicando Exclude")
                tasks = [tk for tk in tasks if tk["sts"] != StatusNum.completada.value]
                tasks.sort(key=lambda tk: tk["pri"], reverse=False)
                
        return tasks
    
    @classmethod
    def summary(cls)-> ResumeTasks:
        tatal_tasks = len(cls.current_tasks)
        completed_tasks = sum(1 for task in cls.current_tasks if task.get("sts") == StatusNum.completada.value)
        total_pomodoros = sum(task.get("est", 0) for task in cls.current_tasks)
        completed_pomodoros = sum(task.get("cmp", 0) for task in cls.current_tasks)


        t = cls.get_task(sort=SortMethods.EXCLUDE_DONE)
        top_3_cat = [task['cat'] for task in t]; print(top_3_cat)
        top_3_cat = Counter(top_3_cat).most_common(3)
        top_3_cat = [{"k": cat, "v": count} for cat, count in top_3_cat]

        resume = ResumeTasks(
            tp=total_pomodoros,
            cp=completed_pomodoros,
            tt=tatal_tasks,
            ct=completed_tasks,
            t3=top_3_cat
        )
        return resume
    
