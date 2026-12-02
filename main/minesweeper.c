#include "minesweeper.h"
#include <string.h>

const ms_level_info_t ms_levels[MS_LEVEL_COUNT] = {
    { 9, 9, 10, 24 },
    { 12, 12, 25, 18 },
    { 16, 16, 40, 13 },
};

enum { CELL_HIDDEN = 0, CELL_REVEALED = 1, CELL_FLAGGED = 2 };

static uint32_t rng_next(uint32_t *state)
{
    uint32_t x = *state ? *state : 0x6d2b79f5u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    return x;
}

static uint32_t next_seed(uint32_t seed)
{
    uint32_t x = seed ? seed : 0x9e3779b9u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return x ? x : 0x9e3779b9u;
}

static uint32_t s_revision_counter;

static unsigned cell_count(const ms_game_t *g)
{
    return (unsigned)g->width * g->height;
}

static void touch(ms_game_t *g)
{
    ++g->revision;
}

static int neighbor_mines(const ms_game_t *g, int x, int y)
{
    int count = 0;
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            if (!dx && !dy) continue;
            int nx = x + dx;
            int ny = y + dy;
            if (nx < 0 || nx >= g->width || ny < 0 || ny >= g->height) continue;
            count += g->mine[(size_t)ny * g->width + nx];
        }
    }
    return count;
}

static void place_mines(ms_game_t *g, int sx, int sy)
{
    bool forbidden[MS_MAX_CELLS] = { false };
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            int x = sx + dx;
            int y = sy + dy;
            if (x >= 0 && x < g->width && y >= 0 && y < g->height)
                forbidden[(size_t)y * g->width + x] = true;
        }
    }

    unsigned placed = 0;
    unsigned attempts = 0;
    unsigned total = cell_count(g);
    while (placed < g->mine_count && attempts++ < 100000) {
        unsigned i = rng_next(&g->seed) % total;
        if (forbidden[i] || g->mine[i]) continue;
        g->mine[i] = 1;
        ++placed;
    }
    for (unsigned i = 0; placed < g->mine_count && i < total; ++i) {
        if (forbidden[i] || g->mine[i]) continue;
        g->mine[i] = 1;
        ++placed;
    }

    for (unsigned i = 0; i < total; ++i) {
        if (g->mine[i]) continue;
        g->adjacent[i] = (uint8_t)neighbor_mines(g, i % g->width, i / g->width);
    }
}

static void finish(ms_game_t *g, ms_status_t status, uint32_t now)
{
    g->status = status;
    g->finished_ms = now;
    g->paused = false;
    touch(g);
}

static void reveal_index(ms_game_t *g, unsigned start, uint32_t now)
{
    uint16_t stack[MS_MAX_CELLS];
    bool queued[MS_MAX_CELLS] = { false };
    unsigned top = 0;
    unsigned total = cell_count(g);
    stack[top++] = (uint16_t)start;
    queued[start] = true;
    bool changed = false;

    while (top) {
        unsigned i = stack[--top];
        if (g->state[i] != CELL_HIDDEN) continue;
        if (g->mine[i]) {
            finish(g, MS_LOST, now);
            return;
        }
        g->state[i] = CELL_REVEALED;
        ++g->revealed;
        changed = true;
        if (g->adjacent[i] != 0) continue;

        int x = (int)(i % g->width);
        int y = (int)(i / g->width);
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                if (!dx && !dy) continue;
                int nx = x + dx;
                int ny = y + dy;
                if (nx < 0 || nx >= g->width || ny < 0 || ny >= g->height) continue;
                unsigned j = (unsigned)ny * g->width + nx;
                if (queued[j] || g->state[j] != CELL_HIDDEN) continue;
                queued[j] = true;
                stack[top++] = (uint16_t)j;
            }
        }
    }

    if (!changed) return;
    if (g->revealed == total - g->mine_count) {
        for (unsigned i = 0; i < total; ++i) {
            if (g->mine[i] && g->state[i] == CELL_HIDDEN) {
                g->state[i] = CELL_FLAGGED;
                ++g->flags;
            }
        }
        finish(g, MS_WON, now);
        return;
    }
    touch(g);
}

void ms_start(ms_game_t *g, ms_level_t level, uint32_t seed, uint32_t now)
{
    (void)now;
    if (!g) return;
    memset(g, 0, sizeof(*g));
    if (level < 0 || level >= MS_LEVEL_COUNT) level = MS_EASY;
    const ms_level_info_t *info = &ms_levels[level];
    g->level = level;
    g->width = info->width;
    g->height = info->height;
    g->mine_count = info->mines;
    g->cx = g->width / 2;
    g->cy = g->height / 2;
    g->status = MS_PLAYING;
    g->seed = seed ? seed : 0x9e3779b9u;
    g->revision = ++s_revision_counter;
}

void ms_restart(ms_game_t *g, uint32_t now)
{
    if (!g) return;
    ms_start(g, g->level, next_seed(g->seed), now);
}

void ms_toggle_pause(ms_game_t *g, uint32_t now)
{
    if (!g || g->status != MS_PLAYING) return;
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

void ms_move(ms_game_t *g, int dx, int dy)
{
    if (!g) return;
    int x = (int)g->cx + dx;
    int y = (int)g->cy + dy;
    if (x < 0) x = 0;
    if (x >= g->width) x = g->width - 1;
    if (y < 0) y = 0;
    if (y >= g->height) y = g->height - 1;
    if (x == g->cx && y == g->cy) return;
    g->cx = (uint8_t)x;
    g->cy = (uint8_t)y;
    touch(g);
}

void ms_reveal(ms_game_t *g, uint32_t now)
{
    if (!g || g->status != MS_PLAYING || g->paused) return;
    unsigned i = (unsigned)g->cy * g->width + g->cx;
    if (g->state[i] != CELL_HIDDEN) return;
    if (!g->started) {
        place_mines(g, g->cx, g->cy);
        g->started = true;
        g->start_ms = now;
    }
    reveal_index(g, i, now);
}

void ms_flag(ms_game_t *g)
{
    if (!g || g->status != MS_PLAYING || g->paused) return;
    unsigned i = (unsigned)g->cy * g->width + g->cx;
    if (g->state[i] == CELL_REVEALED) return;
    if (g->state[i] == CELL_HIDDEN) {
        g->state[i] = CELL_FLAGGED;
        ++g->flags;
    } else {
        g->state[i] = CELL_HIDDEN;
        if (g->flags) --g->flags;
    }
    touch(g);
}

void ms_chord(ms_game_t *g, uint32_t now)
{
    if (!g || g->status != MS_PLAYING || g->paused) return;
    unsigned i = (unsigned)g->cy * g->width + g->cx;
    if (g->state[i] != CELL_REVEALED || g->adjacent[i] == 0) return;

    int x = (int)g->cx;
    int y = (int)g->cy;
    unsigned flags = 0;
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            if (!dx && !dy) continue;
            int nx = x + dx;
            int ny = y + dy;
            if (nx < 0 || nx >= g->width || ny < 0 || ny >= g->height) continue;
            if (g->state[(size_t)ny * g->width + nx] == CELL_FLAGGED) ++flags;
        }
    }
    if (flags != g->adjacent[i]) return;

    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            if (!dx && !dy) continue;
            int nx = x + dx;
            int ny = y + dy;
            if (nx < 0 || nx >= g->width || ny < 0 || ny >= g->height) continue;
            unsigned j = (unsigned)ny * g->width + nx;
            if (g->state[j] != CELL_HIDDEN) continue;
            reveal_index(g, j, now);
            if (g->status != MS_PLAYING) return;
        }
    }
}

uint32_t ms_elapsed_ms(const ms_game_t *g, uint32_t now)
{
    if (!g || !g->started) return 0;
    uint32_t end = g->status == MS_PLAYING
                 ? (g->paused ? g->pause_started_ms : now)
                 : g->finished_ms;
    if (end < g->start_ms) return 0;
    uint32_t elapsed = end - g->start_ms;
    return elapsed >= g->paused_total_ms ? elapsed - g->paused_total_ms : 0;
}

int ms_remaining(const ms_game_t *g)
{
    if (!g) return 0;
    return (int)g->mine_count - (int)g->flags;
}

ms_action_t ms_input(ms_game_t *g, uint32_t buttons, uint8_t dir, uint32_t now)
{
    if (!g) return MS_ACTION_NONE;
    uint32_t pressed = buttons & ~g->prev_buttons;
    g->prev_buttons = buttons;

    if (pressed & (1u << 9)) ms_toggle_pause(g, now);
    if (pressed & (1u << 8)) return MS_ACTION_BACK;

    if (g->paused) {
        if (pressed & (1u << 3)) ms_restart(g, now);
        return MS_ACTION_NONE;
    }

    if (g->status != MS_PLAYING) {
        if (pressed & (1u << 3)) ms_restart(g, now);
        return MS_ACTION_NONE;
    }

    if (pressed & (1u << 3)) {
        ms_restart(g, now);
        return MS_ACTION_NONE;
    }
    if (pressed & (1u << 0)) {
        ms_reveal(g, now);
        if (g->status != MS_PLAYING) return MS_ACTION_NONE;
    }
    if (pressed & (1u << 1)) ms_flag(g);
    if (pressed & (1u << 2)) {
        ms_chord(g, now);
        if (g->status != MS_PLAYING) return MS_ACTION_NONE;
    }

    int dx = 0;
    int dy = 0;
    if (dir & 1) dy = -1;
    else if (dir & 2) dy = 1;
    else if (dir & 8) dx = -1;
    else if (dir & 4) dx = 1;

    uint8_t move = 0;
    if (dy < 0) move = 1;
    else if (dy > 0) move = 2;
    else if (dx < 0) move = 3;
    else if (dx > 0) move = 4;

    if (move != g->prev_dir) {
        g->prev_dir = move;
        if (move) {
            ms_move(g, dx, dy);
            g->next_repeat_ms = now + 250;
        } else {
            g->next_repeat_ms = 0;
        }
    } else if (move && now >= g->next_repeat_ms) {
        ms_move(g, dx, dy);
        g->next_repeat_ms = now + 90;
    }
    return MS_ACTION_NONE;
}
