# Error 500 en `/tasks` y `/summary-tasks` por campos vacíos en Notion

- **Fecha:** 2026-12-03
- **Estado:** corregido en `main`; **pendiente desplegar** en producción
- **Afecta:** `GET /tasks`, `GET /summary-tasks` (y por lo tanto el dashboard y la lista del dispositivo). `GET /conections` y `/openapi.json` siguen respondiendo 200.
- **Dominios probados:** `api.j-cardenas.com` y `api.jcardenash.dev`, ambos con 500.

## Síntoma

Postman (colección `server-api/postman/`) devuelve `500 Internal Server Error` en las dos rutas que consultan Notion.

## Causa

En la base de Notion había una sola tarea, `Cargar experiencia en APE`, con **Categoría** y **Pomodoros Completados** vacíos.
Para los campos vacíos Notion devuelve `null` (no `{}` ni `[]`), y `Notion.get_tasks_api()` en `server-api/app/services/notion.py` encadenaba `.get()` sobre ese valor:

```
AttributeError: 'NoneType' object has no attribute 'get'
```

Aunque se esquivara eso, `categorias[0]` habría lanzado `IndexError` con la lista de categorías vacía.
FastAPI convierte cualquiera de los dos en un 500.

## Corrección aplicada (local)

En `server-api/app/services/notion.py`:

- Helper `_prop_value(props, prop, key)` que devuelve `None` si la propiedad falta o es `null`.
- Cada campo cae a un valor por defecto: estado y prioridad `""`, pomodoros `0`, fecha `None`.
- Sin categoría → `CategoryNum.na` (`0`, que el firmware ya muestra como "NA").

Verificado contra la base real de Notion (solo lectura) con un arnés local:

| Código | Resultado |
|---|---|
| Anterior | `AttributeError: 'NoneType' object has no attribute 'get'` |
| Corregido | `summary -> {'tp': 1, 'cp': 0, 'tt': 1, 'ct': 0, 't3': [{'k': 0, 'v': 1}]}` |

## Pendiente

1. ~~Hacer commit de `notion.py`~~ (hecho en `main`). Falta `server-api/postman/`.
2. Desplegar `notion.py` en el servidor de producción y reiniciar `uvicorn`.
3. Volver a correr la colección de Postman contra producción.
4. Arreglar el `venv` local de `server-api`: el Python del sistema es 3.14, el venv perdió `requests` y varias versiones fijadas en `requirements.txt` no tienen paquetes para 3.14. Recrearlo con Python 3.12.

**Mientras tanto:** asignar una categoría a toda tarea en Notion y poner "Pomodoros Completados" en 0 evita el 500 con el servidor actual.

## Lección

Cualquier propiedad de Notion puede venir `null`. Toda lectura de `properties` debe tolerarlo; conviene agregar una prueba con una página que tenga todos los campos vacíos.
