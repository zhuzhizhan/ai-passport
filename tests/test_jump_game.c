#include "jump_game.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define F(x) ((int32_t)((x) * 65536.0))

static void tick(jg_game_t *g, uint32_t buttons, uint8_t dir, uint32_t now)
{
    jg_step(g, buttons, dir, now);
}

static void settle(jg_game_t *g)
{
    for (int i = 0; i < 80 && !g->player.on_ground; ++i)
        tick(g, 0, 0, (uint32_t)(i + 1) * 16);
}

static void test_levels(void)
{
    for (uint8_t i = 0; i < JG_LEVEL_COUNT; ++i) {
        assert(jg_levels[i].width == JG_MAX_WIDTH);
        assert(jg_levels[i].height == JG_MAX_HEIGHT);
        assert(jg_levels[i].spawn_x < jg_levels[i].width);
        assert(jg_levels[i].goal_count == 1);
        assert(jg_levels[i].checkpoint_count >= 1);
        assert(jg_levels[i].enemy_count <= JG_MAX_ENEMIES);
        assert(jg_levels[i].mover_count <= JG_MAX_MOVERS);

        jg_game_t g;
        jg_start(&g, i, 0);
        for (uint8_t c = 0; c < jg_levels[i].checkpoint_count; ++c) {
            const jg_point_t *p = &jg_levels[i].checkpoints[c];
            assert(g.tiles[(size_t)p->y * g.width + p->x] == JG_CHECKPOINT);
            assert(g.tiles[(size_t)(p->y + 1) * g.width + p->x] == JG_SOLID);
        }
        const jg_point_t *goal = &jg_levels[i].goal[0];
        assert(g.tiles[(size_t)goal->y * g.width + goal->x] == JG_GOAL);
    }
}

static void test_gravity_and_ground(void)
{
    jg_game_t g;
    jg_start(&g, 0, 1000);
    assert(g.lives == 3 && g.coins == 0 && g.score == 0);
    g.player.y -= 5 << 16;
    g.player.on_ground = false;
    int32_t y0 = g.player.y;
    tick(&g, 0, 0, 1016);
    assert(g.player.y > y0);
    settle(&g);
    assert(g.player.on_ground);
    int32_t ground_y = g.player.y;
    tick(&g, 0, 0, 2000);
    assert(g.player.on_ground && g.player.y == ground_y);
}

static void test_jump_and_run(void)
{
    jg_game_t g;
    jg_start(&g, 0, 0);
    settle(&g);
    int32_t x0 = g.player.x;
    tick(&g, 1u << 0, 4, 2000);
    assert(g.player.vy < 0);
    assert(g.player.x > x0);
    assert(!g.player.on_ground);
    for (int i = 0; i < 20; ++i) tick(&g, 0, 4, 2016 + (uint32_t)i * 16);
    assert(g.player.x > x0);
}

static void test_coins(void)
{
    jg_game_t g;
    jg_start(&g, 0, 0);
    settle(&g);
    for (int i = 0; i < 120 && g.coins == 0; ++i)
        tick(&g, 0, 4, 1000 + (uint32_t)i * 16);
    assert(g.coins > 0);
    assert(g.score >= 100);
}

static void test_enemy_damage_and_stomp(void)
{
    jg_game_t g;
    jg_start(&g, 0, 0);
    settle(&g);
    const jg_enemy_t *e = &g.enemies[0];
    g.player.x = e->x;
    g.player.y = e->y;
    g.player.vx = 0;
    g.player.vy = 0;
    g.player.on_ground = true;
    uint8_t lives = g.lives;
    tick(&g, 0, 0, 3000);
    assert(g.lives == lives - 1);

    jg_start(&g, 0, 0);
    settle(&g);
    e = &g.enemies[0];
    g.player.x = e->x;
    g.player.y = e->y - F(JG_PLAYER_H) / 2;
    g.player.vx = 0;
    g.player.vy = F(1.0);
    g.player.on_ground = false;
    g.player.can_air_jump = false;
    tick(&g, 0, 0, 4000);
    assert(!g.enemies[0].alive);
    assert(g.score >= 200);
    assert(g.player.can_air_jump);
}

static void test_double_jump(void)
{
    jg_game_t g;
    jg_start(&g, 0, 0);
    settle(&g);
    assert(g.player.can_air_jump);

    tick(&g, 1u << 0, 0, 1000);
    assert(g.player.vy < 0);
    assert(g.player.can_air_jump);

    tick(&g, 0, 0, 1016);
    int32_t vy = g.player.vy;
    tick(&g, 1u << 0, 0, 1032);
    assert(g.player.vy < vy);
    assert(!g.player.can_air_jump);

    tick(&g, 0, 0, 1048);
    g.player.vy = 0;
    tick(&g, 1u << 0, 0, 1064);
    assert(g.player.vy > 0);

    for (int i = 0; i < 80 && !g.player.on_ground; ++i)
        tick(&g, 0, 0, 1100 + (uint32_t)i * 16);
    assert(g.player.on_ground && g.player.can_air_jump);
}

static void test_spring(void)
{
    jg_game_t g;
    jg_start(&g, 0, 0);
    g.player.x = (25 * JG_TILE + 3) << 16;
    g.player.y = (11 * JG_TILE - JG_PLAYER_H) << 16;
    g.player.vx = 0;
    g.player.vy = F(1.0);
    g.player.on_ground = false;
    tick(&g, 0, 0, 5000);
    assert(g.player.vy < 0);
}

static void test_checkpoint_and_goal(void)
{
    jg_game_t g;
    jg_start(&g, 0, 0);
    g.player.x = (44 * JG_TILE + 3) << 16;
    g.player.y = (11 * JG_TILE - JG_PLAYER_H) << 16;
    g.player.vy = 0;
    g.player.on_ground = true;
    tick(&g, 0, 0, 6000);
    assert(g.checkpoint_x != (2 * JG_TILE + 3) << 16);

    g.player.x = (76 * JG_TILE + 3) << 16;
    g.player.y = (11 * JG_TILE - JG_PLAYER_H) << 16;
    g.player.vy = 0;
    g.player.on_ground = true;
    tick(&g, 0, 0, 7000);
    assert(g.completed);
}

static void test_pause_and_death(void)
{
    jg_game_t g;
    jg_start(&g, 0, 0);
    settle(&g);
    tick(&g, 0, 0, 1000);
    uint32_t base = jg_elapsed_ms(&g, 2000);
    jg_toggle_pause(&g, 2000);
    assert(jg_elapsed_ms(&g, 5000) == base);
    jg_toggle_pause(&g, 5000);
    assert(jg_elapsed_ms(&g, 6000) == base + 1000);

    g.player.y = (JG_MAX_HEIGHT * JG_TILE + 100) << 16;
    tick(&g, 0, 0, 7000);
    assert(g.lives == 2);
}

static size_t find_tile(const jg_game_t *g, uint8_t tile)
{
    for (size_t i = 0; i < (size_t)g->width * g->height; ++i)
        if (g->tiles[i] == tile) return i;
    return JG_MAX_TILES;
}

static void test_brick_and_item_block(void)
{
    jg_game_t g;
    jg_start(&g, 0, 0);

    size_t brick = find_tile(&g, JG_BRICK);
    assert(brick < JG_MAX_TILES);
    g.player.x = ((int32_t)(brick % g.width) * JG_TILE + 3) << 16;
    g.player.y = ((int32_t)(brick / g.width + 1) * JG_TILE) << 16;
    g.player.vy = -F(1.0);
    g.player.on_ground = false;
    uint16_t score = g.score;
    tick(&g, 0, 0, 8000);
    assert(g.tiles[brick] == JG_EMPTY);
    assert(g.score > score);

    jg_start(&g, 0, 0);
    size_t block = find_tile(&g, JG_ITEM_BLOCK);
    assert(block < JG_MAX_TILES);
    g.player.x = ((int32_t)(block % g.width) * JG_TILE + 3) << 16;
    g.player.y = ((int32_t)(block / g.width + 1) * JG_TILE) << 16;
    g.player.vy = -F(1.0);
    g.player.on_ground = false;
    tick(&g, 0, 0, 9000);
    assert(g.tiles[block] == JG_USED_BLOCK);
    assert(g.item_count > 0 && g.items[0].active);

    g.player.x = g.items[0].x;
    g.player.y = g.items[0].y;
    g.player.vy = 0;
    g.player.on_ground = true;
    tick(&g, 0, 0, 9016);
    assert(g.shield);
}

static void test_shield_absorbs_enemy(void)
{
    jg_game_t g;
    jg_start(&g, 0, 0);
    settle(&g);
    const jg_enemy_t *e = &g.enemies[0];
    g.shield = true;
    g.player.x = e->x;
    g.player.y = e->y;
    g.player.vy = 0;
    g.player.on_ground = true;
    uint8_t lives = g.lives;
    tick(&g, 0, 0, 9500);
    assert(g.lives == lives);
    assert(!g.shield);
    assert(!g.enemies[0].alive);
}

static void test_movers_exist_and_move(void)
{
    jg_game_t g;
    jg_start(&g, 0, 0);
    assert(g.mover_count > 0);
    int32_t x0 = g.movers[0].x;
    tick(&g, 0, 0, 1000);
    assert(g.movers[0].x != x0);
}

int main(void)
{
    test_levels();
    test_gravity_and_ground();
    test_jump_and_run();
    test_double_jump();
    test_coins();
    test_enemy_damage_and_stomp();
    test_spring();
    test_checkpoint_and_goal();
    test_pause_and_death();
    test_movers_exist_and_move();
    test_brick_and_item_block();
    test_shield_absorbs_enemy();
    puts("Jump Adventure tests passed");
    return 0;
}
