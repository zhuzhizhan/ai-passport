#pragma once

#include "gamepad_ui.h"
#include "jump_game.h"
#include <stdbool.h>
#include <stdint.h>

typedef enum {
    JUMP_VIEW_CONNECT,
    JUMP_VIEW_LEVELS,
    JUMP_VIEW_GAME,
} jump_view_page_t;

void jump_view_init(void);
void jump_view_activate(void);
void jump_view_render(jump_view_page_t page, const jg_game_t *game,
                      unsigned level_selected,
                      const gamepad_ui_t *pad, unsigned connect_selected,
                      const uint32_t best[JG_LEVEL_COUNT],
                      bool has_run, bool new_record,
                      int battery, uint32_t now, bool connected);
