/*
 * LVGL allocator backed by PSRAM (CONFIG_LV_USE_CUSTOM_MALLOC).
 *
 * LVGL's built-in pool was a fixed 64 KB in internal RAM and ran ~76% full. Effects such as
 * rotating the whole pet need a ~110 KB layer buffer, which cannot fit there (and LVGL crashes
 * when a layer allocation fails). The 8 MB PSRAM has plenty of room, and moving LVGL out also
 * frees internal RAM for Wi-Fi, BLE and TLS. The display flush buffers are separate: they are
 * allocated by esp_lvgl_port with DMA-capable memory and are not affected.
 */
#include "lvgl.h"
#include "esp_heap_caps.h"

#if LV_USE_STDLIB_MALLOC == LV_STDLIB_CUSTOM

#define LV_PSRAM_CAPS (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)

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
    void *p = heap_caps_malloc(size, LV_PSRAM_CAPS);
    if (p == NULL) {
        /* PSRAM exhausted (should not happen): fall back to any memory. */
        p = heap_caps_malloc(size, MALLOC_CAP_8BIT);
    }
    return p;
}

void *lv_realloc_core(void *p, size_t new_size)
{
    void *np = heap_caps_realloc(p, new_size, LV_PSRAM_CAPS);
    if (np == NULL && new_size > 0) {
        np = heap_caps_realloc(p, new_size, MALLOC_CAP_8BIT);
    }
    return np;
}

void lv_free_core(void *p)
{
    heap_caps_free(p);
}

void lv_mem_monitor_core(lv_mem_monitor_t *mon_p)
{
    multi_heap_info_t info;
    heap_caps_get_info(&info, LV_PSRAM_CAPS);
    size_t total = heap_caps_get_total_size(LV_PSRAM_CAPS);
    mon_p->total_size = total;
    mon_p->free_size = info.total_free_bytes;
    mon_p->free_biggest_size = info.largest_free_block;
    mon_p->free_cnt = info.free_blocks;
    mon_p->used_cnt = info.allocated_blocks;
    mon_p->max_used = total - info.minimum_free_bytes;
    mon_p->used_pct = total ? (uint8_t)(100 - (100 * info.total_free_bytes) / total) : 0;
    mon_p->frag_pct = info.total_free_bytes
                          ? (uint8_t)(100 - (100 * info.largest_free_block) / info.total_free_bytes)
                          : 0;
}

lv_result_t lv_mem_test_core(void)
{
    return heap_caps_check_integrity(LV_PSRAM_CAPS, false) ? LV_RESULT_OK : LV_RESULT_INVALID;
}

#endif /* LV_STDLIB_CUSTOM */
