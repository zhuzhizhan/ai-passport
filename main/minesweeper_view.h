#pragma once

#include "gamepad_ui.h"
#include "minesweeper.h"
#include <stdbool.h>
#include <stdint.h>

typedef enum {
    MS_VIEW_CONNECT,
    MS_VIEW_DIFFICULTY,
    MS_VIEW_GAME,
} ms_view_page_t;

void ms_view_init(void);
void ms_view_activate(void);
void ms_view_render(ms_view_page_t page, const ms_game_t *game,
                    unsigned difficulty_selected,
                    const gamepad_ui_t *pad, unsigned connect_selected,
                    const uint32_t best[MS_LEVEL_COUNT],
                    bool has_game, bool new_record,
                    int battery, uint32_t now, bool connected);
