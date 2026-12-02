#pragma once

#include <stdbool.h>
#include <stdint.h>

#define MS_MAX_W 16
#define MS_MAX_H 16
#define MS_MAX_CELLS (MS_MAX_W * MS_MAX_H)
#define MS_LEVEL_COUNT 3

typedef enum { MS_EASY = 0, MS_MEDIUM = 1, MS_HARD = 2 } ms_level_t;
typedef enum { MS_PLAYING = 0, MS_WON = 1, MS_LOST = 2 } ms_status_t;
typedef enum { MS_ACTION_NONE = 0, MS_ACTION_BACK = 1 } ms_action_t;

typedef struct {
    uint8_t width, height, mines, cell_size;
} ms_level_info_t;

typedef struct {
    ms_level_t level;
    uint8_t width, height, mine_count;
    uint8_t state[MS_MAX_CELLS];
    uint8_t mine[MS_MAX_CELLS];
    uint8_t adjacent[MS_MAX_CELLS];
    uint8_t cx, cy;
    uint16_t revealed, flags;
    ms_status_t status;
    bool started, paused;
    uint32_t seed;
    uint32_t start_ms, finished_ms, pause_started_ms, paused_total_ms;
    uint32_t prev_buttons;
    uint32_t revision;
    uint32_t next_repeat_ms;
    uint8_t prev_dir;
} ms_game_t;

extern const ms_level_info_t ms_levels[MS_LEVEL_COUNT];

void ms_start(ms_game_t *g, ms_level_t level, uint32_t seed, uint32_t now);
void ms_restart(ms_game_t *g, uint32_t now);
void ms_toggle_pause(ms_game_t *g, uint32_t now);
void ms_move(ms_game_t *g, int dx, int dy);
void ms_reveal(ms_game_t *g, uint32_t now);
void ms_flag(ms_game_t *g);
void ms_chord(ms_game_t *g, uint32_t now);
uint32_t ms_elapsed_ms(const ms_game_t *g, uint32_t now);
int ms_remaining(const ms_game_t *g);
ms_action_t ms_input(ms_game_t *g, uint32_t buttons, uint8_t dir, uint32_t now);
