#include "jump_levels.h"

#define S JG_SOLID
#define P JG_PLATFORM
#define SPR JG_SPRING
#define SPK JG_SPIKE
#define B JG_BRICK
#define I JG_ITEM_BLOCK
#define PP JG_PIPE

static const jg_rect_t l1_rects[] = {
    { 0, 12, 29, 3, S }, { 31, 12, 25, 3, S }, { 58, 12, 22, 3, S },
    { 6, 9, 4, 1, P }, { 13, 7, 4, 1, P }, { 22, 9, 3, 1, P },
    { 34, 8, 4, 1, P }, { 41, 6, 4, 1, P }, { 48, 9, 4, 1, P },
    { 64, 8, 4, 1, P }, { 70, 6, 4, 1, P },
    { 10, 9, 2, 1, B }, { 12, 9, 1, 1, I }, { 13, 9, 2, 1, B },
    { 21, 10, 2, 2, PP },
    { 25, 11, 1, 1, SPR }, { 52, 11, 2, 1, SPK },
};
static const jg_point_t l1_coins[] = {
    { 6, 8 }, { 7, 8 }, { 13, 6 }, { 14, 6 }, { 22, 8 }, { 23, 8 },
    { 34, 7 }, { 35, 7 }, { 41, 5 }, { 42, 5 }, { 48, 8 }, { 49, 8 },
    { 64, 7 }, { 65, 7 }, { 70, 5 }, { 71, 5 }, { 4, 11 }, { 10, 11 },
    { 37, 11 }, { 61, 11 },
};
static const jg_point_t l1_checkpoints[] = { { 44, 11 } };
static const jg_point_t l1_goal[] = { { 76, 11 } };
static const jg_enemy_spawn_t l1_enemies[] = {
    { 18, 11, -1 }, { 38, 11, 1 }, { 62, 11, -1 },
};
static const jg_mover_spawn_t l1_movers[] = { { 30, 5, 0, 6, 1 } };

static const jg_rect_t l2_rects[] = {
    { 0, 12, 20, 3, S }, { 23, 12, 15, 3, S }, { 41, 12, 15, 3, S },
    { 59, 12, 21, 3, S },
    { 5, 9, 4, 1, P }, { 12, 7, 4, 1, P }, { 26, 8, 5, 1, P },
    { 34, 6, 4, 1, P }, { 45, 9, 5, 1, P }, { 52, 7, 4, 1, P },
    { 63, 8, 5, 1, P }, { 70, 5, 4, 1, P },
    { 9, 9, 3, 1, B }, { 12, 9, 1, 1, I }, { 43, 9, 1, 1, I },
    { 15, 10, 2, 2, PP },
    { 18, 11, 1, 1, SPR }, { 34, 11, 2, 1, SPK },
};
static const jg_point_t l2_coins[] = {
    { 5, 8 }, { 6, 8 }, { 12, 6 }, { 13, 6 }, { 26, 7 }, { 27, 7 },
    { 34, 5 }, { 35, 5 }, { 45, 8 }, { 46, 8 }, { 52, 6 }, { 53, 6 },
    { 63, 7 }, { 64, 7 }, { 70, 4 }, { 71, 4 }, { 3, 11 }, { 17, 11 },
    { 30, 11 }, { 49, 11 }, { 61, 11 },
};
static const jg_point_t l2_checkpoints[] = { { 44, 11 } };
static const jg_point_t l2_goal[] = { { 76, 11 } };
static const jg_enemy_spawn_t l2_enemies[] = {
    { 16, 11, -1 }, { 36, 11, 1 }, { 50, 11, -1 }, { 66, 11, 1 },
};
static const jg_mover_spawn_t l2_movers[] = { { 28, 5, 0, 5, 1 } };

static const jg_rect_t l3_rects[] = {
    { 0, 12, 15, 3, S }, { 18, 12, 12, 3, S }, { 33, 12, 10, 3, S },
    { 46, 12, 10, 3, S }, { 59, 12, 21, 3, S },
    { 4, 9, 3, 1, P }, { 10, 7, 3, 1, P }, { 20, 8, 4, 1, P },
    { 27, 6, 4, 1, P }, { 36, 9, 4, 1, P }, { 43, 7, 4, 1, P },
    { 50, 9, 4, 1, P }, { 56, 6, 4, 1, P }, { 64, 8, 4, 1, P },
    { 71, 5, 4, 1, P },
    { 7, 9, 2, 1, B }, { 9, 9, 1, 1, I }, { 10, 9, 2, 1, B },
    { 46, 9, 1, 1, I }, { 47, 9, 2, 1, B }, { 60, 10, 2, 2, PP },
    { 21, 11, 1, 1, SPR }, { 47, 11, 1, 1, SPR }, { 53, 11, 2, 1, SPK },
};
static const jg_point_t l3_coins[] = {
    { 4, 8 }, { 5, 8 }, { 10, 6 }, { 11, 6 }, { 20, 7 }, { 21, 7 },
    { 27, 5 }, { 28, 5 }, { 36, 8 }, { 37, 8 }, { 43, 6 }, { 44, 6 },
    { 50, 8 }, { 51, 8 }, { 56, 5 }, { 57, 5 }, { 64, 7 }, { 65, 7 },
    { 71, 4 }, { 72, 4 }, { 3, 11 }, { 16, 11 }, { 31, 11 }, { 39, 11 },
    { 62, 11 },
};
static const jg_point_t l3_checkpoints[] = { { 48, 11 } };
static const jg_point_t l3_goal[] = { { 76, 11 } };
static const jg_enemy_spawn_t l3_enemies[] = {
    { 12, 11, -1 }, { 23, 11, 1 }, { 37, 11, -1 },
    { 52, 11, 1 }, { 63, 11, -1 }, { 70, 11, 1 },
};
static const jg_mover_spawn_t l3_movers[] = {
    { 20, 5, 0, 6, 1 }, { 48, 5, 1, 4, -1 }, { 64, 6, 0, 5, 1 },
};

const jg_level_t jg_levels[JG_LEVEL_COUNT] = {
    {
        .width = JG_MAX_WIDTH, .height = JG_MAX_HEIGHT,
        .spawn_x = 2, .spawn_y = 11,
        .rects = l1_rects, .rect_count = sizeof(l1_rects) / sizeof(l1_rects[0]),
        .coins = l1_coins, .coin_count = sizeof(l1_coins) / sizeof(l1_coins[0]),
        .checkpoints = l1_checkpoints,
        .checkpoint_count = sizeof(l1_checkpoints) / sizeof(l1_checkpoints[0]),
        .goal = l1_goal, .goal_count = sizeof(l1_goal) / sizeof(l1_goal[0]),
        .enemies = l1_enemies, .enemy_count = sizeof(l1_enemies) / sizeof(l1_enemies[0]),
        .movers = l1_movers, .mover_count = sizeof(l1_movers) / sizeof(l1_movers[0]),
    },
    {
        .width = JG_MAX_WIDTH, .height = JG_MAX_HEIGHT,
        .spawn_x = 2, .spawn_y = 11,
        .rects = l2_rects, .rect_count = sizeof(l2_rects) / sizeof(l2_rects[0]),
        .coins = l2_coins, .coin_count = sizeof(l2_coins) / sizeof(l2_coins[0]),
        .checkpoints = l2_checkpoints,
        .checkpoint_count = sizeof(l2_checkpoints) / sizeof(l2_checkpoints[0]),
        .goal = l2_goal, .goal_count = sizeof(l2_goal) / sizeof(l2_goal[0]),
        .enemies = l2_enemies, .enemy_count = sizeof(l2_enemies) / sizeof(l2_enemies[0]),
        .movers = l2_movers, .mover_count = sizeof(l2_movers) / sizeof(l2_movers[0]),
    },
    {
        .width = JG_MAX_WIDTH, .height = JG_MAX_HEIGHT,
        .spawn_x = 2, .spawn_y = 11,
        .rects = l3_rects, .rect_count = sizeof(l3_rects) / sizeof(l3_rects[0]),
        .coins = l3_coins, .coin_count = sizeof(l3_coins) / sizeof(l3_coins[0]),
        .checkpoints = l3_checkpoints,
        .checkpoint_count = sizeof(l3_checkpoints) / sizeof(l3_checkpoints[0]),
        .goal = l3_goal, .goal_count = sizeof(l3_goal) / sizeof(l3_goal[0]),
        .enemies = l3_enemies, .enemy_count = sizeof(l3_enemies) / sizeof(l3_enemies[0]),
        .movers = l3_movers, .mover_count = sizeof(l3_movers) / sizeof(l3_movers[0]),
    },
};
