#pragma once

#include "esp_err.h"
#include "minesweeper.h"

void ms_store_load_all(uint32_t best[MS_LEVEL_COUNT]);
esp_err_t ms_store_save(ms_level_t level, uint32_t seconds);
