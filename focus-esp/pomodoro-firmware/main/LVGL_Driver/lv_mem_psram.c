/*
 * Asignador de memoria de LVGL (CONFIG_LV_USE_CUSTOM_MALLOC): todo a PSRAM.
 *
 * Con CONFIG_LV_USE_CLIB_MALLOC, el malloc de ESP-IDF solo manda a PSRAM los bloques
 * >= CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL (16 KB); los objetos LVGL son pequeños y acababan
 * todos en RAM interna, que necesitan WiFi y TLS (una pantalla llena dejaba < 3 KB libres).
 *
 * Los búferes de dibujo no pasan por aquí: LVGL_Driver.c los reserva en RAM interna con DMA.
 */
#include "lvgl.h"
#include "esp_heap_caps.h"

#if LV_USE_STDLIB_MALLOC == LV_STDLIB_CUSTOM

#define LV_MEM_CAPS (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)

void lv_mem_init(void)
{
}

void lv_mem_deinit(void)
{
}

lv_mem_pool_t lv_mem_add_pool(void *mem, size_t bytes)
{
    LV_UNUSED(mem);
    LV_UNUSED(bytes);
    return NULL;
}

void lv_mem_remove_pool(lv_mem_pool_t pool)
{
    LV_UNUSED(pool);
}

void *lv_malloc_core(size_t size)
{
    void *p = heap_caps_malloc(size, LV_MEM_CAPS);
    return p ? p : heap_caps_malloc(size, MALLOC_CAP_8BIT);   // sin PSRAM libre: interna
}

void *lv_realloc_core(void *p, size_t new_size)
{
    void *n = heap_caps_realloc(p, new_size, LV_MEM_CAPS);
    return n ? n : heap_caps_realloc(p, new_size, MALLOC_CAP_8BIT);
}

void lv_free_core(void *p)
{
    heap_caps_free(p);
}

void lv_mem_monitor_core(lv_mem_monitor_t *mon)
{
    multi_heap_info_t info;
    heap_caps_get_info(&info, LV_MEM_CAPS);
    mon->total_size = info.total_free_bytes + info.total_allocated_bytes;
    mon->free_size = info.total_free_bytes;
    mon->free_biggest_size = info.largest_free_block;
    mon->free_cnt = info.free_blocks;
    mon->used_cnt = info.allocated_blocks;
    mon->max_used = mon->total_size - info.minimum_free_bytes;
    mon->used_pct = mon->total_size ? 100 - (100 * mon->free_size) / mon->total_size : 0;
    mon->frag_pct = mon->free_size ? 100 - (100 * mon->free_biggest_size) / mon->free_size : 0;
}

lv_result_t lv_mem_test_core(void)
{
    return heap_caps_check_integrity(LV_MEM_CAPS, false) ? LV_RESULT_OK : LV_RESULT_INVALID;
}

#endif
