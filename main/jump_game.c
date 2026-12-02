#include "jump_game.h"
#include "jump_levels.h"
#include <string.h>

#define FP_SHIFT 16
#define FP_ONE (1 << FP_SHIFT)
#define FP(x) ((int32_t)((x) * (double)FP_ONE))

#define WALK_SPEED FP(1.0)
#define RUN_SPEED FP(1.6)
#define JUMP_VY (-FP(4.5))
#define JUMP_CUT (-FP(2.0))
#define GRAVITY FP(0.20)
#define MAX_FALL FP(6.0)
#define SPRING_VY (-FP(6.0))
#define ENEMY_SPEED FP(0.5)
#define MOVER_SPEED FP(0.5)
#define FP_TO_TILE(v) ((int)((v) >> (FP_SHIFT + 4)))

static uint8_t tile_at(const jg_game_t *g, int tx, int ty)
{
    if (tx < 0 || tx >= g->width) return JG_SOLID;
    if (ty < 0 || ty >= g->height) return JG_EMPTY;
    return g->tiles[(size_t)ty * g->width + tx];
}

static bool is_solid(uint8_t tile)
{
    return tile == JG_SOLID || tile == JG_PLATFORM || tile == JG_SPRING ||
           tile == JG_BRICK || tile == JG_ITEM_BLOCK || tile == JG_USED_BLOCK ||
           tile == JG_PIPE;
}

static bool overlap(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                    int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && ax + aw > bx && ay < by + bh && ay + ah > by;
}

static void touch(jg_game_t *g)
{
    ++g->revision;
}

static void set_checkpoint_tile(jg_game_t *g, int tx, int ty)
{
    g->checkpoint_x = ((int32_t)tx * JG_TILE + (JG_TILE - JG_PLAYER_W) / 2) << FP_SHIFT;
    g->checkpoint_y = ((int32_t)(ty + 1) * JG_TILE - JG_PLAYER_H) << FP_SHIFT;
}

static void respawn(jg_game_t *g)
{
    g->player.x = g->checkpoint_x;
    g->player.y = g->checkpoint_y;
    g->player.vx = 0;
    g->player.vy = 0;
    g->player.on_ground = false;
    g->player.on_mover = -1;
    g->player.can_air_jump = true;
}

static void spawn_item(jg_game_t *g, int tx, int ty)
{
    if (g->item_count >= JG_MAX_ITEMS) return;
    jg_item_t *item = &g->items[g->item_count++];
    item->x = ((int32_t)tx * JG_TILE + (JG_TILE - JG_ITEM_SIZE) / 2) << FP_SHIFT;
    item->y = ((int32_t)ty * JG_TILE - JG_ITEM_SIZE) << FP_SHIFT;
    item->vx = FP(0.5);
    item->vy = 0;
    item->active = true;
}

static void hit_block(jg_game_t *g, int tx, int ty)
{
    size_t idx = (size_t)ty * g->width + tx;
    uint8_t tile = g->tiles[idx];
    if (tile == JG_BRICK) {
        g->tiles[idx] = JG_EMPTY;
        g->score += 50;
        touch(g);
    } else if (tile == JG_ITEM_BLOCK) {
        g->tiles[idx] = JG_USED_BLOCK;
        spawn_item(g, tx, ty);
        touch(g);
    }
}

static void update_items(jg_game_t *g)
{
    for (uint8_t i = 0; i < g->item_count; ++i) {
        jg_item_t *item = &g->items[i];
        if (!item->active) continue;

        item->x += item->vx;
        int left = FP_TO_TILE(item->x);
        int right = FP_TO_TILE(item->x + JG_ITEM_SIZE * FP_ONE - 1);
        int mid_y = FP_TO_TILE(item->y + JG_ITEM_SIZE * FP_ONE / 2);
        if (item->vx > 0 && is_solid(tile_at(g, right, mid_y))) {
            item->x = ((int32_t)right * JG_TILE << FP_SHIFT) -
                      JG_ITEM_SIZE * FP_ONE;
            item->vx = -item->vx;
        } else if (item->vx < 0 && is_solid(tile_at(g, left, mid_y))) {
            item->x = ((int32_t)(left + 1) * JG_TILE) << FP_SHIFT;
            item->vx = -item->vx;
        }

        item->y += item->vy;
        item->vy += GRAVITY;
        if (item->vy > MAX_FALL) item->vy = MAX_FALL;
        if (item->vy > 0) {
            int bottom = FP_TO_TILE(item->y + JG_ITEM_SIZE * FP_ONE - 1);
            int mid_x = FP_TO_TILE(item->x + JG_ITEM_SIZE * FP_ONE / 2);
            if (is_solid(tile_at(g, mid_x, bottom))) {
                item->y = ((int32_t)bottom * JG_TILE << FP_SHIFT) -
                          JG_ITEM_SIZE * FP_ONE;
                item->vy = 0;
            }
        }

        if ((item->y >> FP_SHIFT) > g->height * JG_TILE + 32) {
            item->active = false;
            continue;
        }
        if (overlap(g->player.x, g->player.y,
                    JG_PLAYER_W * FP_ONE, JG_PLAYER_H * FP_ONE,
                    item->x, item->y,
                    JG_ITEM_SIZE * FP_ONE, JG_ITEM_SIZE * FP_ONE)) {
            item->active = false;
            g->shield = true;
            g->score += 300;
            touch(g);
        }
    }
}

static void die(jg_game_t *g, uint32_t now)
{
    if (g->completed || g->game_over) return;
    if (g->lives > 0) --g->lives;
    if (g->lives == 0) {
        g->game_over = true;
        g->finished_ms = now;
        g->paused = false;
    } else {
        respawn(g);
    }
    touch(g);
}

static void update_movers(jg_game_t *g)
{
    for (uint8_t i = 0; i < g->mover_count; ++i) {
        jg_mover_t *m = &g->movers[i];
        int32_t old_x = m->x;
        int32_t old_y = m->y;

        if (m->vx) {
            m->x += m->vx;
            if (m->x <= m->min_x) {
                m->x = m->min_x;
                m->vx = -m->vx;
            } else if (m->x >= m->max_x) {
                m->x = m->max_x;
                m->vx = -m->vx;
            }
        }
        if (m->vy) {
            m->y += m->vy;
            if (m->y <= m->min_y) {
                m->y = m->min_y;
                m->vy = -m->vy;
            } else if (m->y >= m->max_y) {
                m->y = m->max_y;
                m->vy = -m->vy;
            }
        }

        if (g->player.on_mover == (int8_t)i) {
            g->player.x += m->x - old_x;
            g->player.y += m->y - old_y;
        }
    }
}

static void move_x(jg_game_t *g, int32_t dx)
{
    jg_player_t *p = &g->player;
    p->x += dx;

    int tx1 = FP_TO_TILE(p->x);
    int tx2 = FP_TO_TILE(p->x + JG_PLAYER_W * FP_ONE - 1);
    int ty1 = FP_TO_TILE(p->y);
    int ty2 = FP_TO_TILE(p->y + JG_PLAYER_H * FP_ONE - 1);
    bool hit = false;

    for (int ty = ty1; ty <= ty2 && !hit; ++ty) {
        for (int tx = tx1; tx <= tx2; ++tx) {
            if (!is_solid(tile_at(g, tx, ty))) continue;
            if (dx > 0) p->x = ((int32_t)tx * JG_TILE << FP_SHIFT) - JG_PLAYER_W * FP_ONE;
            else if (dx < 0) p->x = ((int32_t)(tx + 1) * JG_TILE) << FP_SHIFT;
            p->vx = 0;
            hit = true;
            break;
        }
    }

    for (uint8_t i = 0; i < g->mover_count; ++i) {
        const jg_mover_t *m = &g->movers[i];
        if (!overlap(p->x, p->y, JG_PLAYER_W * FP_ONE, JG_PLAYER_H * FP_ONE,
                     m->x, m->y, JG_MOVER_W * FP_ONE, JG_MOVER_H * FP_ONE))
            continue;
        if (p->x + JG_PLAYER_W * FP_ONE / 2 < m->x + JG_MOVER_W * FP_ONE / 2)
            p->x = m->x - JG_PLAYER_W * FP_ONE;
        else
            p->x = m->x + JG_MOVER_W * FP_ONE;
        p->vx = 0;
        break;
    }
}

static void move_y(jg_game_t *g, int32_t dy)
{
    jg_player_t *p = &g->player;
    p->y += dy;
    p->on_mover = -1;

    int tx1 = FP_TO_TILE(p->x);
    int tx2 = FP_TO_TILE(p->x + JG_PLAYER_W * FP_ONE - 1);
    int ty1 = FP_TO_TILE(p->y);
    int ty2 = FP_TO_TILE(p->y + JG_PLAYER_H * FP_ONE - 1);
    bool hit = false;

    for (int ty = ty1; ty <= ty2 && !hit; ++ty) {
        for (int tx = tx1; tx <= tx2; ++tx) {
            uint8_t tile = tile_at(g, tx, ty);
            if (!is_solid(tile)) continue;
            if (dy > 0) {
                p->y = ((int32_t)ty * JG_TILE << FP_SHIFT) - JG_PLAYER_H * FP_ONE;
                p->vy = 0;
                p->on_ground = true;
                if (tile == JG_SPRING) {
                    p->vy = SPRING_VY;
                    p->on_ground = false;
                }
            } else if (dy < 0) {
                p->y = ((int32_t)(ty + 1) * JG_TILE) << FP_SHIFT;
                p->vy = 0;
                if (tile == JG_BRICK || tile == JG_ITEM_BLOCK)
                    hit_block(g, tx, ty);
            }
            hit = true;
            break;
        }
    }

    for (uint8_t i = 0; i < g->mover_count; ++i) {
        const jg_mover_t *m = &g->movers[i];
        if (!overlap(p->x, p->y, JG_PLAYER_W * FP_ONE, JG_PLAYER_H * FP_ONE,
                     m->x, m->y, JG_MOVER_W * FP_ONE, JG_MOVER_H * FP_ONE))
            continue;
        if (dy > 0) {
            p->y = m->y - JG_PLAYER_H * FP_ONE;
            p->vy = 0;
            p->on_ground = true;
            p->on_mover = (int8_t)i;
        } else if (dy < 0) {
            p->y = m->y + JG_MOVER_H * FP_ONE;
            p->vy = 0;
        }
        break;
    }
}

static void update_enemies(jg_game_t *g)
{
    for (uint8_t i = 0; i < g->enemy_count; ++i) {
        jg_enemy_t *e = &g->enemies[i];
        if (!e->alive) continue;
        e->x += e->vx;

        int left = FP_TO_TILE(e->x);
        int right = FP_TO_TILE(e->x + JG_ENEMY_W * FP_ONE - 1);
        int top = FP_TO_TILE(e->y);
        int bottom = FP_TO_TILE(e->y + JG_ENEMY_H * FP_ONE - 1);
        int front = e->vx > 0 ? right + 1 : left - 1;

        bool wall = is_solid(tile_at(g, front, top)) ||
                    is_solid(tile_at(g, front, bottom));
        bool ground = is_solid(tile_at(g, front, bottom + 1));
        if (wall || !ground) {
            e->vx = -e->vx;
            e->x += e->vx;
        }
    }
}

static bool enemy_collision(jg_game_t *g, uint32_t now)
{
    for (uint8_t i = 0; i < g->enemy_count; ++i) {
        jg_enemy_t *e = &g->enemies[i];
        if (!e->alive) continue;
        if (!overlap(g->player.x, g->player.y,
                     JG_PLAYER_W * FP_ONE, JG_PLAYER_H * FP_ONE,
                     e->x, e->y, JG_ENEMY_W * FP_ONE, JG_ENEMY_H * FP_ONE))
            continue;
        int32_t player_bottom = g->player.y + JG_PLAYER_H * FP_ONE;
        if (g->player.vy > 0 && player_bottom - e->y < 10 * FP_ONE) {
            e->alive = false;
            g->player.vy = -FP(3.5);
            g->player.can_air_jump = true;
            g->score += 200;
            touch(g);
        } else if (g->shield) {
            g->shield = false;
            e->alive = false;
            g->player.vy = -FP(3.0);
            g->score += 100;
            touch(g);
        } else {
            die(g, now);
            return true;
        }
    }
    return false;
}

static bool collect_tiles(jg_game_t *g, uint32_t now)
{
    jg_player_t *p = &g->player;
    int tx1 = FP_TO_TILE(p->x);
    int tx2 = FP_TO_TILE(p->x + JG_PLAYER_W * FP_ONE - 1);
    int ty1 = FP_TO_TILE(p->y);
    int ty2 = FP_TO_TILE(p->y + JG_PLAYER_H * FP_ONE - 1);

    for (int ty = ty1; ty <= ty2; ++ty) {
        for (int tx = tx1; tx <= tx2; ++tx) {
            if (tx < 0 || tx >= g->width || ty < 0 || ty >= g->height) continue;
            size_t idx = (size_t)ty * g->width + tx;
            uint8_t tile = g->tiles[idx];
            if (tile == JG_COIN) {
                g->tiles[idx] = JG_EMPTY;
                ++g->coins;
                g->score += 100;
                touch(g);
            } else if (tile == JG_CHECKPOINT) {
                set_checkpoint_tile(g, tx, ty);
            } else if (tile == JG_GOAL) {
                g->completed = true;
                g->finished_ms = now;
                g->paused = false;
                touch(g);
                return true;
            } else if (tile == JG_SPIKE) {
                if (g->shield) {
                    g->shield = false;
                    g->tiles[idx] = JG_EMPTY;
                    touch(g);
                } else {
                    die(g, now);
                    return true;
                }
            }
        }
    }
    return false;
}

void jg_start(jg_game_t *g, uint8_t level, uint32_t now)
{
    if (!g) return;
    memset(g, 0, sizeof(*g));
    if (level >= JG_LEVEL_COUNT) level = 0;
    const jg_level_t *l = &jg_levels[level];

    g->level = level;
    g->width = l->width;
    g->height = l->height;
    g->lives = 3;
    g->shield = false;
    g->start_ms = now;
    g->revision = 1;
    g->player.on_mover = -1;
    g->player.can_air_jump = true;

    for (uint8_t r = 0; r < l->rect_count; ++r) {
        const jg_rect_t *rect = &l->rects[r];
        for (uint8_t y = 0; y < rect->h; ++y) {
            for (uint8_t x = 0; x < rect->w; ++x) {
                int tx = rect->x + x;
                int ty = rect->y + y;
                if (tx < g->width && ty < g->height)
                    g->tiles[(size_t)ty * g->width + tx] = rect->tile;
            }
        }
    }
    for (uint8_t i = 0; i < l->coin_count; ++i) {
        const jg_point_t *p = &l->coins[i];
        if (p->x < g->width && p->y < g->height)
            g->tiles[(size_t)p->y * g->width + p->x] = JG_COIN;
    }
    for (uint8_t i = 0; i < l->checkpoint_count; ++i) {
        const jg_point_t *p = &l->checkpoints[i];
        if (p->x < g->width && p->y < g->height)
            g->tiles[(size_t)p->y * g->width + p->x] = JG_CHECKPOINT;
    }
    for (uint8_t i = 0; i < l->goal_count; ++i) {
        const jg_point_t *p = &l->goal[i];
        if (p->x < g->width && p->y < g->height)
            g->tiles[(size_t)p->y * g->width + p->x] = JG_GOAL;
    }

    g->player.x = ((int32_t)l->spawn_x * JG_TILE +
                   (JG_TILE - JG_PLAYER_W) / 2) << FP_SHIFT;
    g->player.y = ((int32_t)(l->spawn_y + 1) * JG_TILE - JG_PLAYER_H) << FP_SHIFT;
    g->player.facing_right = true;
    g->checkpoint_x = g->player.x;
    g->checkpoint_y = g->player.y;

    g->enemy_count = l->enemy_count < JG_MAX_ENEMIES ? l->enemy_count : JG_MAX_ENEMIES;
    for (uint8_t i = 0; i < g->enemy_count; ++i) {
        const jg_enemy_spawn_t *s = &l->enemies[i];
        jg_enemy_t *e = &g->enemies[i];
        e->x = ((int32_t)s->x * JG_TILE + (JG_TILE - JG_ENEMY_W) / 2) << FP_SHIFT;
        e->y = ((int32_t)(s->y + 1) * JG_TILE - JG_ENEMY_H) << FP_SHIFT;
        e->vx = (s->dir < 0 ? -ENEMY_SPEED : ENEMY_SPEED);
        e->alive = true;
    }

    g->mover_count = l->mover_count < JG_MAX_MOVERS ? l->mover_count : JG_MAX_MOVERS;
    for (uint8_t i = 0; i < g->mover_count; ++i) {
        const jg_mover_spawn_t *s = &l->movers[i];
        jg_mover_t *m = &g->movers[i];
        m->x = (int32_t)s->x * JG_TILE << FP_SHIFT;
        m->y = (int32_t)s->y * JG_TILE << FP_SHIFT;
        if (s->axis == 0) {
            m->min_x = m->x;
            m->max_x = m->x + (int32_t)s->range * JG_TILE * FP_ONE;
            m->vx = (s->dir < 0 ? -MOVER_SPEED : MOVER_SPEED);
        } else {
            m->min_y = m->y;
            m->max_y = m->y + (int32_t)s->range * JG_TILE * FP_ONE;
            m->vy = (s->dir < 0 ? -MOVER_SPEED : MOVER_SPEED);
        }
    }
}

void jg_restart(jg_game_t *g, uint32_t now)
{
    if (g) jg_start(g, g->level, now);
}

void jg_toggle_pause(jg_game_t *g, uint32_t now)
{
    if (!g || g->completed || g->game_over) return;
    if (g->paused) {
        if (now >= g->pause_started_ms)
            g->paused_total_ms += now - g->pause_started_ms;
        g->paused = false;
    } else {
        g->paused = true;
        g->pause_started_ms = now;
    }
    touch(g);
}

jg_action_t jg_step(jg_game_t *g, uint32_t buttons, uint8_t dir, uint32_t now)
{
    if (!g) return JG_ACTION_NONE;

    uint32_t pressed = buttons & ~g->prev_buttons;
    g->prev_buttons = buttons;

    if (pressed & (1u << 9)) jg_toggle_pause(g, now);
    if (pressed & (1u << 8)) return JG_ACTION_BACK;

    if (g->paused) {
        if (pressed & (1u << 3)) jg_restart(g, now);
        return JG_ACTION_NONE;
    }
    if (g->completed || g->game_over) {
        if (pressed & (1u << 3)) jg_restart(g, now);
        return JG_ACTION_NONE;
    }
    if (pressed & (1u << 3)) {
        jg_restart(g, now);
        return JG_ACTION_NONE;
    }

    update_movers(g);

    bool was_ground = g->player.on_ground;
    g->player.on_ground = false;
    if (pressed & (1u << 0)) {
        if (was_ground) {
            g->player.vy = JUMP_VY;
            g->player.on_mover = -1;
            g->player.can_air_jump = true;
        } else if (g->player.can_air_jump) {
            g->player.vy = JUMP_VY;
            g->player.on_mover = -1;
            g->player.can_air_jump = false;
        }
    }
    if (!(buttons & (1u << 0)) && g->player.vy < JUMP_CUT)
        g->player.vy = JUMP_CUT;

    int move = (dir & 8) ? -1 : (dir & 4) ? 1 : 0;
    int32_t speed = (buttons & (1u << 1)) ? RUN_SPEED : WALK_SPEED;
    g->player.vx = move * speed;
    if (move) g->player.facing_right = move > 0;

    if (!g->player.on_ground) {
        g->player.vy += GRAVITY;
        if (g->player.vy > MAX_FALL) g->player.vy = MAX_FALL;
    }

    move_x(g, g->player.vx);
    move_y(g, g->player.vy);
    if (g->player.on_ground) g->player.can_air_jump = true;
    update_items(g);

    update_enemies(g);
    if (enemy_collision(g, now)) return JG_ACTION_NONE;
    if (collect_tiles(g, now)) return JG_ACTION_NONE;
    if ((g->player.y >> FP_SHIFT) > g->height * JG_TILE + 32) {
        die(g, now);
        return JG_ACTION_NONE;
    }

    touch(g);
    return JG_ACTION_NONE;
}

uint32_t jg_elapsed_ms(const jg_game_t *g, uint32_t now)
{
    if (!g) return 0;
    uint32_t end = (g->completed || g->game_over)
                 ? g->finished_ms
                 : (g->paused ? g->pause_started_ms : now);
    if (end < g->start_ms) return 0;
    uint32_t elapsed = end - g->start_ms;
    return elapsed >= g->paused_total_ms ? elapsed - g->paused_total_ms : 0;
}

int jg_remaining_lives(const jg_game_t *g)
{
    return g ? g->lives : 0;
}
