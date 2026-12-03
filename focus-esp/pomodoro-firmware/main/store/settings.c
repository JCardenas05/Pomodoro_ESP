#include "settings.h"
#include <string.h>
#include "esp_log.h"
#include "nvs.h"

static const char *TAG = "SETTINGS";

#define NVS_NAMESPACE     "focus"
#define NVS_KEY           "settings"
#define SETTINGS_MAGIC    0x53455431  // "SET1"
#define SETTINGS_VERSION  1           // subir al cambiar settings_t

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t size;
    settings_t data;
} settings_blob_t;

static const settings_t k_defaults = {
    .brightness = 80,
    .dim_after_s = 60,
    .off_after_s = 10 * 60,
    .focus_min = 25,
    .short_break_min = 5,
    .long_break_min = 15,
    .flip_to_pause = 1,
};

static settings_t s_settings;

static uint8_t clamp_u8(uint8_t v, uint8_t lo, uint8_t hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

static void sanitize(settings_t *s)
{
    s->brightness = clamp_u8(s->brightness, 10, 100);
    s->focus_min = clamp_u8(s->focus_min, 5, 90);
    s->short_break_min = clamp_u8(s->short_break_min, 1, 30);
    s->long_break_min = clamp_u8(s->long_break_min, 5, 60);
    s->flip_to_pause = s->flip_to_pause ? 1 : 0;
}

void settings_init(void)
{
    s_settings = k_defaults;
    nvs_handle_t nvs;
    if (nvs_open(NVS_NAMESPACE, NVS_READONLY, &nvs) != ESP_OK) return;
    settings_blob_t blob;
    size_t size = sizeof(blob);
    if (nvs_get_blob(nvs, NVS_KEY, &blob, &size) == ESP_OK && size == sizeof(blob) &&
        blob.magic == SETTINGS_MAGIC && blob.version == SETTINGS_VERSION && blob.size == sizeof(settings_t)) {
        s_settings = blob.data;
        sanitize(&s_settings);
        ESP_LOGI(TAG, "Brillo %d %%, enfoque %d/%d/%d min, atenuar %d s, apagar %d s, voltear %d",
                 s_settings.brightness, s_settings.focus_min, s_settings.short_break_min,
                 s_settings.long_break_min, s_settings.dim_after_s, s_settings.off_after_s,
                 s_settings.flip_to_pause);
    }
    nvs_close(nvs);
}

const settings_t *settings_get(void)
{
    return &s_settings;
}

void settings_set(const settings_t *s)
{
    settings_t next = *s;
    sanitize(&next);
    if (memcmp(&next, &s_settings, sizeof(next)) == 0) return;
    s_settings = next;

    settings_blob_t blob = { SETTINGS_MAGIC, SETTINGS_VERSION, sizeof(settings_t), s_settings };
    nvs_handle_t nvs;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &nvs);
    if (err == ESP_OK) {
        err = nvs_set_blob(nvs, NVS_KEY, &blob, sizeof(blob));
        if (err == ESP_OK) err = nvs_commit(nvs);
        nvs_close(nvs);
    }
    if (err != ESP_OK) ESP_LOGW(TAG, "No se pudieron guardar: %s", esp_err_to_name(err));
}
