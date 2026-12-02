#include "minesweeper.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static size_t find_hidden(ms_game_t *g)
{
    for (size_t i = 0; i < (size_t)g->width * g->height; ++i)
        if (g->state[i] == 0) return i;
    return MS_MAX_CELLS;
}

static void reveal_all_safe(ms_game_t *g, uint32_t now)
{
    for (uint8_t y = 0; y < g->height; ++y) {
        for (uint8_t x = 0; x < g->width; ++x) {
            size_t i = (size_t)y * g->width + x;
            if (!g->mine[i] && g->state[i] == 0) {
                g->cx = x;
                g->cy = y;
                ms_reveal(g, now);
            }
        }
    }
}

static void test_levels(void)
{
    assert(ms_levels[MS_EASY].width == 9 && ms_levels[MS_EASY].height == 9);
    assert(ms_levels[MS_EASY].mines == 10 && ms_levels[MS_EASY].cell_size == 24);
    assert(ms_levels[MS_MEDIUM].width == 12 && ms_levels[MS_MEDIUM].mines == 25);
    assert(ms_levels[MS_HARD].width == 16 && ms_levels[MS_HARD].mines == 40);
}

static void test_first_click_and_flood(void)
{
    ms_game_t g;
    ms_start(&g, MS_EASY, 1234, 1000);
    assert(g.width == 9 && g.height == 9 && g.mine_count == 10);
    assert(!g.started && g.status == MS_PLAYING);
    ms_reveal(&g, 1100);
    size_t center = (size_t)g.cy * g.width + g.cx;
    assert(g.started && !g.mine[center] && g.adjacent[center] == 0);
    assert(g.revealed > 1 && g.status == MS_PLAYING);
    unsigned mines = 0;
    for (size_t i = 0; i < MS_MAX_CELLS; ++i) mines += g.mine[i];
    assert(mines == 10);
}

static void test_flag_and_remaining(void)
{
    ms_game_t g;
    ms_start(&g, MS_EASY, 7, 0);
    ms_reveal(&g, 10);
    size_t hidden = find_hidden(&g);
    assert(hidden < MS_MAX_CELLS);
    g.cx = hidden % g.width;
    g.cy = hidden / g.width;
    assert(ms_remaining(&g) == 10);
    ms_flag(&g);
    assert(g.state[hidden] == 2 && ms_remaining(&g) == 9);
    ms_flag(&g);
    assert(g.state[hidden] == 0 && ms_remaining(&g) == 10);
}

static void test_win_and_lose(void)
{
    ms_game_t g;
    ms_start(&g, MS_EASY, 99, 0);
    ms_reveal(&g, 1);
    reveal_all_safe(&g, 5);
    assert(g.status == MS_WON);
    assert(ms_elapsed_ms(&g, 5) == 4);

    ms_start(&g, MS_EASY, 99, 0);
    ms_reveal(&g, 1);
    size_t mine = 0;
    while (!g.mine[mine]) ++mine;
    g.cx = mine % g.width;
    g.cy = mine / g.width;
    ms_reveal(&g, 5);
    assert(g.status == MS_LOST);
    assert(ms_elapsed_ms(&g, 5) == 4);
}

static void test_pause_and_repeat(void)
{
    ms_game_t g;
    ms_start(&g, MS_EASY, 5, 0);
    ms_reveal(&g, 1000);
    uint32_t base = ms_elapsed_ms(&g, 2000);
    assert(base == 1000);
    ms_toggle_pause(&g, 2000);
    assert(ms_elapsed_ms(&g, 5000) == base);
    ms_toggle_pause(&g, 5000);
    assert(ms_elapsed_ms(&g, 6000) == base + 1000);

    uint8_t x = g.cx;
    ms_input(&g, 0, 4, 10000);
    assert(g.cx == x + 1);
    ms_input(&g, 0, 4, 10100);
    assert(g.cx == x + 1);
    ms_input(&g, 0, 4, 10250);
    assert(g.cx == x + 2);
    ms_input(&g, 0, 4, 10340);
    assert(g.cx == x + 3);
    ms_input(&g, 0, 0, 10400);
}

static void test_button_edges_and_bounds(void)
{
    ms_game_t g;
    ms_start(&g, MS_EASY, 11, 0);
    ms_reveal(&g, 1);
    size_t hidden = find_hidden(&g);
    assert(hidden < MS_MAX_CELLS);
    g.cx = hidden % g.width;
    g.cy = hidden / g.width;

    g.cx = 0;
    g.cy = 0;
    ms_move(&g, -1, -1);
    assert(g.cx == 0 && g.cy == 0);

    g.cx = hidden % g.width;
    g.cy = hidden / g.width;
    ms_input(&g, 1u << 1, 0, 2000);
    assert(g.state[hidden] == 2);
    ms_input(&g, 1u << 1, 0, 2010);
    assert(g.state[hidden] == 2);
    ms_input(&g, 0, 0, 2020);
    ms_input(&g, 1u << 1, 0, 2030);
    assert(g.state[hidden] == 0);
}

static void test_chord(void)
{
    ms_game_t g;
    ms_start(&g, MS_EASY, 1, 0);
    g.started = true;
    g.start_ms = 0;
    g.revealed = 1;
    memset(g.state, 0, sizeof(g.state));
    memset(g.mine, 0, sizeof(g.mine));
    memset(g.adjacent, 0, sizeof(g.adjacent));
    g.state[10] = 1;
    g.mine[0] = 1;
    g.adjacent[10] = 1;
    g.state[0] = 2;
    g.cx = 1;
    g.cy = 1;
    ms_chord(&g, 100);
    assert(g.status == MS_PLAYING);
    assert(g.revealed > 1);

    ms_start(&g, MS_EASY, 1, 0);
    g.started = true;
    g.start_ms = 0;
    g.revealed = 1;
    memset(g.state, 0, sizeof(g.state));
    memset(g.mine, 0, sizeof(g.mine));
    memset(g.adjacent, 0, sizeof(g.adjacent));
    g.state[10] = 1;
    g.mine[0] = 1;
    g.adjacent[10] = 1;
    g.state[1] = 2;
    g.cx = 1;
    g.cy = 1;
    ms_chord(&g, 100);
    assert(g.status == MS_LOST);
}

static void test_restart(void)
{
    ms_game_t g;
    ms_start(&g, MS_MEDIUM, 42, 0);
    uint32_t seed = g.seed;
    ms_reveal(&g, 10);
    assert(g.revealed > 0);
    ms_restart(&g, 20);
    assert(g.level == MS_MEDIUM && g.seed != seed);
    assert(g.revealed == 0 && !g.started && g.status == MS_PLAYING);
}

int main(void)
{
    test_levels();
    test_first_click_and_flood();
    test_flag_and_remaining();
    test_win_and_lose();
    test_pause_and_repeat();
    test_button_edges_and_bounds();
    test_chord();
    test_restart();
    puts("Minesweeper tests passed");
    return 0;
}
