#pragma once

#include "esp_err.h"
#include "jump_game.h"

void jg_store_load_all(uint32_t best[JG_LEVEL_COUNT]);
esp_err_t jg_store_save(uint8_t level, uint32_t seconds);
