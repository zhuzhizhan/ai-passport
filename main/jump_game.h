#pragma once

#include <stdbool.h>
#include <stdint.h>

#define JG_TILE 16
#define JG_MAX_WIDTH 80
#define JG_MAX_HEIGHT 15
#define JG_MAX_TILES (JG_MAX_WIDTH * JG_MAX_HEIGHT)
#define JG_LEVEL_COUNT 3
#define JG_MAX_ENEMIES 12
#define JG_MAX_MOVERS 4
#define JG_MAX_ITEMS 4
#define JG_ITEM_SIZE 10
#define JG_PLAYER_W 10
#define JG_PLAYER_H 14
#define JG_ENEMY_W 8
#define JG_ENEMY_H 12
#define JG_MOVER_W 32
#define JG_MOVER_H 16

typedef enum {
    JG_EMPTY = 0,
    JG_SOLID,
    JG_PLATFORM,
    JG_COIN,
    JG_SPRING,
    JG_CHECKPOINT,
    JG_GOAL,
    JG_SPIKE,
    JG_BRICK,
    JG_ITEM_BLOCK,
    JG_USED_BLOCK,
    JG_PIPE,
} jg_tile_t;

typedef enum { JG_ACTION_NONE = 0, JG_ACTION_BACK = 1 } jg_action_t;

typedef struct { uint8_t x, y, w, h, tile; } jg_rect_t;
typedef struct { uint8_t x, y; } jg_point_t;
typedef struct { uint8_t x, y; int8_t dir; } jg_enemy_spawn_t;
typedef struct {
    uint8_t x, y, axis, range;
    int8_t dir;
} jg_mover_spawn_t;

typedef struct {
    uint8_t width, height;
    uint8_t spawn_x, spawn_y;
    const jg_rect_t *rects; uint8_t rect_count;
    const jg_point_t *coins; uint8_t coin_count;
    const jg_point_t *checkpoints; uint8_t checkpoint_count;
    const jg_point_t *goal; uint8_t goal_count;
    const jg_enemy_spawn_t *enemies; uint8_t enemy_count;
    const jg_mover_spawn_t *movers; uint8_t mover_count;
} jg_level_t;

extern const jg_level_t jg_levels[JG_LEVEL_COUNT];

typedef struct {
    int32_t x, y, vx, vy;
    bool on_ground, facing_right;
    bool can_air_jump;
    int8_t on_mover;
} jg_player_t;

typedef struct {
    int32_t x, y, vx;
    bool alive;
} jg_enemy_t;

typedef struct {
    int32_t x, y, min_x, min_y, max_x, max_y, vx, vy;
} jg_mover_t;

typedef struct {
    int32_t x, y, vx, vy;
    bool active;
} jg_item_t;

typedef struct {
    uint8_t level;
    uint8_t width, height;
    uint8_t tiles[JG_MAX_TILES];
    jg_player_t player;
    jg_enemy_t enemies[JG_MAX_ENEMIES];
    uint8_t enemy_count;
    jg_mover_t movers[JG_MAX_MOVERS];
    uint8_t mover_count;
    jg_item_t items[JG_MAX_ITEMS];
    uint8_t item_count;
    bool shield;
    uint8_t lives;
    uint16_t coins, score;
    int32_t checkpoint_x, checkpoint_y;
    bool paused, completed, game_over;
    uint32_t start_ms, finished_ms, paused_total_ms, pause_started_ms;
    uint32_t prev_buttons;
    uint32_t revision;
    uint8_t prev_dir;
} jg_game_t;

void jg_start(jg_game_t *g, uint8_t level, uint32_t now);
void jg_restart(jg_game_t *g, uint32_t now);
void jg_toggle_pause(jg_game_t *g, uint32_t now);
jg_action_t jg_step(jg_game_t *g, uint32_t buttons, uint8_t dir, uint32_t now);
uint32_t jg_elapsed_ms(const jg_game_t *g, uint32_t now);
int jg_remaining_lives(const jg_game_t *g);
