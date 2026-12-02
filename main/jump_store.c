#include "jump_store.h"
#include "nvs.h"
#include "nvs_flash.h"

#define JG_NVS_NAMESPACE "iine_app"

static const char *const s_keys[JG_LEVEL_COUNT] = {
    "jp_1", "jp_2", "jp_3",
};

void jg_store_load_all(uint32_t best[JG_LEVEL_COUNT])
{
    for (int i = 0; i < JG_LEVEL_COUNT; ++i) best[i] = 0;
    nvs_handle_t handle;
    if (nvs_open(JG_NVS_NAMESPACE, NVS_READONLY, &handle) != ESP_OK) return;
    for (int i = 0; i < JG_LEVEL_COUNT; ++i) {
        uint32_t value = 0;
        if (nvs_get_u32(handle, s_keys[i], &value) == ESP_OK) best[i] = value;
    }
    nvs_close(handle);
}

esp_err_t jg_store_save(uint8_t level, uint32_t seconds)
{
    if (level >= JG_LEVEL_COUNT) return ESP_ERR_INVALID_ARG;
    nvs_handle_t handle;
    esp_err_t err = nvs_open(JG_NVS_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) return err;
    err = nvs_set_u32(handle, s_keys[level], seconds);
    if (err == ESP_OK) err = nvs_commit(handle);
    nvs_close(handle);
    return err;
}
