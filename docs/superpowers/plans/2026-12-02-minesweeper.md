<p align="right">
  <a href="2026-12-02-minesweeper.zh_CN.md">简体中文</a> · <strong>English</strong>
</p>

# Minesweeper Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Add a three-difficulty Minesweeper game to the dedicated gamepad firmware, playable with the connected BLE controller, with pause, results, best times, and a new top-level menu.

**Architecture:** Add a pure host-testable `minesweeper` module, a thin NVS best-time store, a new main-menu view, and a Minesweeper view that draws the whole board in one LVGL `DRAW_MAIN` callback. Extend `gamepad_ui` with a ready helper and a "back to main menu" action. `main.c` owns the top-level mode and fans controller input into the active app.

**Tech Stack:** ESP-IDF 5.5.3, ESP32-C3, LVGL 9.5, NimBLE, NVS, FreeRTOS, host C tests, Python gates.

## Global Constraints

- Do not change `components/bsp`, `bsp_pins.h`, or `partitions.csv`.
- Do not break the existing L1241 private BLE path, HID fallback, bonding, or raw diagnostics.
- All LVGL access outside the LVGL task must hold `bsp_lvgl_lock()`.
- BLE and button callbacks only enqueue; never block or touch LVGL.
- Minesweeper must require a ready controller and must keep the BLE connection alive while playing.
- No per-cell LVGL objects; use one board object with a custom draw callback.
- Chinese display text must be covered by the generated fonts and `tools/check_glyphs.py`.
- Do not edit `docs/CHANGELOG*`.
- Exact Chinese UI copy is normative in the paired `zh_CN` plan; this English document stays CJK-free.

---

## File Structure

- `main/minesweeper.c/.h` — pure rules, cursor, timer, input edges/repeat.
- `main/minesweeper_store.c/.h` — NVS best times.
- `main/minesweeper_view.c/.h` — difficulty, game, pause/result/disconnect views.
- `main/app_menu_view.c/.h` — main menu.
- `main/app_ui.c/.h` — shared LVGL helpers for the new views.
- `main/gamepad_ui.c/.h` — ready helper and menu action.
- `main/gamepad_view.c/.h` — activate hook and menu-row rendering.
- `main/gamepad_text.h` — additional Chinese copy macros.
- `main/main.c` — top-level modes and input fan-out.
- `tests/test_minesweeper.c` — host tests.
- `tools/validate.sh` — add the host test.
- `main/CMakeLists.txt` — add new sources.

---

### Task 1: Pure Minesweeper module and host tests

**Files:**
- Create: `main/minesweeper.h`, `main/minesweeper.c`
- Create: `tests/test_minesweeper.c`
- Modify: `tools/validate.sh`

**Interfaces:**
- Produces `ms_level_info_t`, `ms_game_t`, `ms_status_t`, `ms_action_t`.
- Produces `ms_start`, `ms_restart`, `ms_toggle_pause`, `ms_move`, `ms_reveal`, `ms_flag`, `ms_chord`, `ms_elapsed_ms`, `ms_remaining`, `ms_input`.
- Level specs: Easy 9x9/10/24px, Medium 12x12/25/18px, Hard 16x16/40/13px.

- [ ] **Step 1: Create the public header**

```c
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
    uint8_t state[MS_MAX_CELLS];      /* 0 hidden, 1 revealed, 2 flagged */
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
```

- [ ] **Step 2: Write the failing host test**

Create `tests/test_minesweeper.c` with these cases:

```c
#include "minesweeper.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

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
    assert(ms_remaining(&g) == 10);
    g.cx = 0; g.cy = 0;
    while (g.state[0] != 0) { g.cx = (g.cx + 1) % g.width; if (g.cx == 0) g.cy++; }
    ms_flag(&g);
    assert(g.state[0] == 2 && ms_remaining(&g) == 9);
    ms_flag(&g);
    assert(g.state[0] == 0 && ms_remaining(&g) == 10);
}

static void test_win_and_lose(void)
{
    ms_game_t g;
    ms_start(&g, MS_EASY, 99, 0);
    ms_reveal(&g, 1);
    reveal_all_safe(&g, 2);
    assert(g.status == MS_WON);
    assert(ms_elapsed_ms(&g, 3) == 2);

    ms_start(&g, MS_EASY, 99, 0);
    ms_reveal(&g, 1);
    size_t mine = 0;
    while (!g.mine[mine]) ++mine;
    g.cx = mine % g.width;
    g.cy = mine / g.width;
    ms_reveal(&g, 5);
    assert(g.status == MS_LOST);
}

static void test_pause_and_repeat(void)
{
    ms_game_t g;
    ms_start(&g, MS_EASY, 5, 0);
    ms_reveal(&g, 1000);
    uint32_t base = ms_elapsed_ms(&g, 2000);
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
    g.cx = 0; g.cy = 0;
    ms_move(&g, -1, -1);
    assert(g.cx == 0 && g.cy == 0);
    g.cx = 0; g.cy = 0;
    while (g.state[0] != 0) { g.cx = (g.cx + 1) % g.width; if (g.cx == 0) g.cy++; }
    ms_input(&g, 1u << 1, 0, 2000);
    assert(g.state[0] == 2);
    ms_input(&g, 1u << 1, 0, 2010);
    assert(g.state[0] == 2);
    ms_input(&g, 0, 0, 2020);
    ms_input(&g, 1u << 1, 0, 2030);
    assert(g.state[0] == 0);
}

int main(void)
{
    test_first_click_and_flood();
    test_flag_and_remaining();
    test_win_and_lose();
    test_pause_and_repeat();
    test_button_edges_and_bounds();
    puts("Minesweeper tests passed");
    return 0;
}
```

- [ ] **Step 3: Run the test and confirm it fails**

Run:

```bash
cc -std=c11 -Wall -Wextra -Werror -Imain tests/test_minesweeper.c main/minesweeper.c -o /tmp/test_minesweeper
```

Expected: `main/minesweeper.c: No such file or directory`.

- [ ] **Step 4: Implement the module**

Implement exactly these behaviors:

1. `ms_levels` table with the three spec rows.
2. `ms_start` clears arrays, centers cursor, sets `status = MS_PLAYING`, `started = false`, `paused = false`, zeroes timers, stores a nonzero seed, increments `revision`.
3. `place_mines()` runs on first reveal; mark the clicked cell and its eight neighbors forbidden; place `mine_count` mines with an internal xorshift PRNG; compute `adjacent[]`.
4. `reveal_index()` ignores flagged/revealed cells; a mine sets `MS_LOST` and `finished_ms`; a zero cell flood-reveals with an iterative stack; a win sets `MS_WON`, `finished_ms`, and flags all mines.
5. `ms_flag` toggles hidden/flagged only; update `flags`.
6. `ms_chord` requires a revealed numbered cell and matching adjacent flags; reveal hidden non-flagged neighbors.
7. `ms_elapsed_ms` excludes `paused_total_ms` and the current pause.
8. `ms_input` detects edges from `prev_buttons`, handles `A/B/X/Y`, `+` pause, `-` back, and direction repeat with 250 ms initial delay and 90 ms interval.
9. `ms_move` clamps the cursor.

- [ ] **Step 5: Run the test and confirm it passes**

Run the command from Step 3 plus:

```bash
/tmp/test_minesweeper
```

Expected: `Minesweeper tests passed`.

- [ ] **Step 6: Add the test to the static gate**

In `tools/validate.sh`, add:

```bash
    "${CC:-cc}" -std=c11 -Wall -Wextra -Werror -Imain \
        tests/test_minesweeper.c main/minesweeper.c \
        -o "${test_dir}/test_minesweeper"
    "${test_dir}/test_minesweeper"
```

- [ ] **Step 7: Commit**

```bash
git add main/minesweeper.c main/minesweeper.h tests/test_minesweeper.c tools/validate.sh
git commit -m "feat(minesweeper): add pure game logic with host tests"
```

---

### Task 2: Gamepad ready helper and main-menu row

**Files:**
- Modify: `main/gamepad_ui.h`, `main/gamepad_ui.c`
- Modify: `tests/test_gamepad_ui.c`
- Modify: `main/gamepad_view.h`, `main/gamepad_view.c`
- Modify: `main/gamepad_text.h`

**Interfaces:**
- Adds `bool gamepad_ui_ready(const gamepad_ui_t *ui);`
- Adds `bool menu;` to `ui_action_t`.
- Adds `void gamepad_view_activate(void);`
- Device list rows become `n + 3`: refresh, filter, back to main menu.

- [ ] **Step 1: Add the ready helper and menu action**

In `gamepad_ui.h`:

```c
typedef struct { bool send; bool menu; gamepad_command_t command; gamepad_peer_t peer; } ui_action_t;
bool gamepad_ui_ready(const gamepad_ui_t *ui);
```

In `gamepad_ui.c`, implement:

```c
bool gamepad_ui_ready(const gamepad_ui_t *ui)
{
    return ui->link == GP_READY ||
           (ui->vendor && (ui->protocol_stage == IINE_WAITING ||
                           ui->protocol_stage == IINE_RECEIVING ||
                           ui->protocol_stage == IINE_NO_INPUT));
}
```

In `gamepad_ui_key`, use `rows = n + 3` and handle the third fixed row:

```c
} else if (ui->selected == n) { action.send = true; action.command = GP_CMD_REFRESH; }
else if (ui->selected == n + 1) { ui->show_all = !ui->show_all; ui->selected = 0; }
else { action.menu = true; }
```

- [ ] **Step 2: Add the menu row to the view**

In `update_devices`, use `rows = n + 3` and render:

```c
} else if (index == n + 1) {
    lv_label_set_text(s_row_name[row],
                      ui->show_all ? TXT_LIST_ONLY_GAMEPAD : TXT_LIST_SHOW_ALL);
    lv_label_set_text(s_row_detail[row], "");
} else {
    lv_label_set_text(s_row_name[row], TXT_LIST_MENU);
    lv_label_set_text(s_row_detail[row], "");
}
```

Add `TXT_LIST_MENU` to `gamepad_text.h` with the exact Chinese copy from the zh_CN plan Task 2.

- [ ] **Step 3: Add the activation hook**

In `gamepad_view.h`:

```c
void gamepad_view_activate(void);
```

In `gamepad_view.c`:

```c
void gamepad_view_activate(void)
{
    if (s_root) lv_screen_load(s_root);
}
```

- [ ] **Step 4: Update host tests**

In `tests/test_gamepad_ui.c`, adjust the row-count assertions to the new `n + 3` layout and add:

```c
static void test_menu_action(void)
{
    gamepad_ui_t ui;
    gamepad_ui_init(&ui);
    gamepad_ui_key(&ui, 1, false);
    gamepad_ui_key(&ui, 1, false);
    ui_action_t action = gamepad_ui_key(&ui, 2, false);
    assert(action.menu && !action.send);
}
```

Call it from `main()` and update the success message.

- [ ] **Step 5: Run tests and build**

Run:

```bash
cc -std=c11 -Wall -Wextra -Werror -Imain tests/test_gamepad_ui.c main/gamepad_ui.c -o /tmp/test_gamepad_ui
/tmp/test_gamepad_ui
idf.py build
```

Expected: UI test passes and firmware builds.

- [ ] **Step 6: Commit**

```bash
git add main/gamepad_ui.c main/gamepad_ui.h main/gamepad_view.c main/gamepad_view.h \
  main/gamepad_text.h tests/test_gamepad_ui.c
git commit -m "feat(minesweeper): add gamepad ready helper and menu row"
```

---

### Task 3: NVS best-time store

**Files:**
- Create: `main/minesweeper_store.c`, `main/minesweeper_store.h`
- Modify: `main/CMakeLists.txt`

**Interfaces:**
- `void ms_store_load_all(uint32_t best[MS_LEVEL_COUNT]);`
- `esp_err_t ms_store_save(ms_level_t level, uint32_t seconds);`
- NVS namespace `iine_app`; keys `ms_easy`, `ms_medium`, `ms_hard`.

- [ ] **Step 1: Implement the store**

Create `minesweeper_store.h`:

```c
#pragma once
#include "esp_err.h"
#include "minesweeper.h"

void ms_store_load_all(uint32_t best[MS_LEVEL_COUNT]);
esp_err_t ms_store_save(ms_level_t level, uint32_t seconds);
```

Create `minesweeper_store.c` using `nvs_open("iine_app", ...)`, `nvs_get_u32`, `nvs_set_u32`, and `nvs_commit`. Map levels to the three keys. On any failure, leave the value at 0 or return the error; never erase the namespace.

- [ ] **Step 2: Add the source and build**

Add `"minesweeper_store.c"` to `main/CMakeLists.txt`. Run:

```bash
idf.py build
```

Expected: `Project build complete.`

- [ ] **Step 3: Commit**

```bash
git add main/minesweeper_store.c main/minesweeper_store.h main/CMakeLists.txt
git commit -m "feat(minesweeper): persist best times in NVS"
```

---

### Task 4: Chinese copy and font regeneration

**Files:**
- Modify: `main/gamepad_text.h`
- Regenerate: `assets/fonts/gamepad_cjk_16.c`, `_20.c`, `_24.c`
- Modify: `assets/README.md`, `assets/README.zh_CN.md`

- [ ] **Step 1: Add the Minesweeper and menu copy**

Add the exact Chinese strings from the zh_CN plan Task 4 to `main/gamepad_text.h`. Use distinct macro names such as `TXT_MENU_TITLE`, `TXT_MENU_GAMEPAD`, `TXT_MENU_MINESWEEPER`, `TXT_MS_TITLE`, `TXT_MS_EASY`, `TXT_MS_MEDIUM`, `TXT_MS_HARD`, `TXT_MS_RESUME`, `TXT_MS_TIME`, `TXT_MS_REMAINING`, `TXT_MS_PAUSED`, `TXT_MS_WON`, `TXT_MS_LOST`, `TXT_MS_NEW_RECORD`, `TXT_MS_NOT_CONNECTED`, `TXT_MS_DISCONNECTED`, `TXT_LIST_MENU`.

- [ ] **Step 2: Regenerate fonts and verify coverage**

Run:

```bash
python3 tools/generate_gamepad_fonts.py
python3 tools/check_glyphs.py
```

Expected: `Glyph coverage: PASS`.

- [ ] **Step 3: Update the asset README character inventory note**

Update both asset README files to state that the fonts also cover the Minesweeper copy in `main/gamepad_text.h`; do not add a new font file.

- [ ] **Step 4: Build and commit**

```bash
idf.py build
git add main/gamepad_text.h assets/fonts assets/README.md assets/README.zh_CN.md
git commit -m "feat(minesweeper): add Chinese copy and refresh fonts"
```

---

### Task 5: Shared helpers and main menu view

**Files:**
- Create: `main/app_ui.c/.h`
- Create: `main/app_menu_view.c/.h`
- Modify: `main/CMakeLists.txt`

**Interfaces:**
- `app_ui_screen_create`, `app_ui_box`, `app_ui_text`, `app_ui_text_wrap`, `app_ui_set_text_color`, `app_ui_header`, `app_ui_footer`, `app_ui_battery`.
- `void app_menu_view_init(void);`
- `void app_menu_view_activate(void);`
- `void app_menu_view_update(int selected, int battery, bool gamepad_ready);`

- [ ] **Step 1: Implement `app_ui`**

Use the same visual constants as `gamepad_view.c` (`0xF3F6FA`, `0x17273E`, `0x586B83`, `0x1B5BDD`, `0xDEEAFC`, `0xD1DCE9`, `0x00775A`, `0xB1312A`). Provide helpers that create a screen, a styled box, a label, a wrapped label, a header with badge, a footer, and a battery label.

- [ ] **Step 2: Implement the main menu**

Create one screen with a title, battery, two 200x70 cards, card labels, a connection status line, and a footer. `app_menu_view_update` highlights the selected card and sets the status line to connected/disconnected.

- [ ] **Step 3: Add sources, build, commit**

```bash
idf.py build
git add main/app_ui.c main/app_ui.h main/app_menu_view.c main/app_menu_view.h main/CMakeLists.txt
git commit -m "feat(minesweeper): add shared UI helpers and main menu"
```

Expected: `Project build complete.`

---

### Task 6: Minesweeper view

**Files:**
- Create: `main/minesweeper_view.c/.h`
- Modify: `main/CMakeLists.txt`

**Interfaces:**
- `typedef enum { MS_VIEW_CONNECT, MS_VIEW_DIFFICULTY, MS_VIEW_GAME } ms_view_page_t;`
- `void ms_view_init(void);`
- `void ms_view_activate(void);`
- `void ms_view_render(ms_view_page_t page, const ms_game_t *game, unsigned difficulty_selected, const gamepad_ui_t *pad, unsigned connect_selected, const uint32_t best[MS_LEVEL_COUNT], bool has_game, bool new_record, int battery, uint32_t now, bool connected);`

**Layout:**

| Element | Position |
| --- | --- |
| Header | title x=16, y=10; badge x=150, y=10, 52x24 |
| Status line | x=16, y=42, width 208 |
| Board | centered; easy 216x216, medium 216x216, hard 208x208; top y=64 |
| Footer line | y=280; hints at 284 and 302 |
| Difficulty rows | x=14, y=72 + i*56, 212x48 |
| Overlay | board area, semi-transparent bg, centered title/hint |

- [ ] **Step 1: Implement the custom board draw**

Create one board object and add a `LV_EVENT_DRAW_MAIN` callback. The callback copies the current `ms_game_t` from a static view-owned snapshot and draws each cell with `lv_draw_rect` and `lv_draw_label`:

```c
static void board_draw(lv_event_t *e)
{
    lv_layer_t *layer = lv_event_get_layer(e);
    lv_obj_t *obj = lv_event_get_target(e);
    lv_area_t coords;
    lv_obj_get_coords(obj, &coords);
    int cell = ms_levels[s_game.level].cell_size;
    for (uint8_t y = 0; y < s_game.height; ++y) {
        for (uint8_t x = 0; x < s_game.width; ++x) {
            size_t i = (size_t)y * s_game.width + x;
            lv_area_t area = {
                coords.x1 + x * cell, coords.y1 + y * cell,
                coords.x1 + (x + 1) * cell - 2, coords.y1 + (y + 1) * cell - 2
            };
            lv_draw_rect_dsc_t rect;
            lv_draw_rect_dsc_init(&rect);
            rect.radius = 2;
            rect.bg_opa = LV_OPA_COVER;
            rect.bg_color = lv_color_hex(cell_color(&s_game, i));
            lv_draw_rect(layer, &rect, &area);
            char text[4] = {0};
            if (cell_text(&s_game, i, text)) {
                lv_draw_label_dsc_t label;
                lv_draw_label_dsc_init(&label);
                label.font = &lv_font_montserrat_14;
                label.color = lv_color_hex(cell_text_color(&s_game, i));
                label.text = text;
                label.text_local = true;
                label.align = LV_TEXT_ALIGN_CENTER;
                lv_draw_label(layer, &label, &area);
            }
            if (s_game.status == MS_PLAYING && i == (size_t)s_game.cy * s_game.width + s_game.cx) {
                lv_draw_rect_dsc_t cursor;
                lv_draw_rect_dsc_init(&cursor);
                cursor.radius = 2;
                cursor.bg_opa = LV_OPA_TRANSP;
                cursor.border_opa = LV_OPA_COVER;
                cursor.border_width = 2;
                cursor.border_color = lv_color_hex(0xFFD928);
                lv_draw_rect(layer, &cursor, &area);
            }
        }
    }
}
```

- [ ] **Step 2: Implement the view pages**

Create a screen, a connection page with scan rows, a difficulty page with four row boxes, and a game page with header, status line, board, footer, and one overlay. The overlay shows pause, win/lose, or disconnect text and hints. `ms_view_render` copies `*game` into the static snapshot, shows the active page, updates text, sets the board position/size for the level, and calls `lv_obj_invalidate(s_board)` when the revision or level changes.

- [ ] **Step 3: Add sources, build, commit**

```bash
idf.py build
git add main/minesweeper_view.c main/minesweeper_view.h main/CMakeLists.txt
git commit -m "feat(minesweeper): add LVGL board and game screens"
```

Expected: `Project build complete.`

---

### Task 7: Top-level app integration

**Files:**
- Modify: `main/main.c`
- Modify: `main/CMakeLists.txt` if needed

**Interfaces:**
- Modes: `APP_MODE_MENU`, `APP_MODE_GAMEPAD`, `APP_MODE_MINESWEEPER`.
- Menu selection 0=gamepad, 1=minesweeper.
- Minesweeper page state: connect, difficulty, game.
- Best-time cache and new-record flag.

- [ ] **Step 1: Add the mode state and view initialization**

```c
typedef enum { APP_MODE_MENU, APP_MODE_GAMEPAD, APP_MODE_MINESWEEPER } app_mode_t;
static app_mode_t s_mode = APP_MODE_MENU;
static unsigned s_menu_selected;
static ms_game_t s_ms;
static ms_view_page_t s_ms_page;
static unsigned s_ms_selected;
static uint32_t s_best[MS_LEVEL_COUNT];
static bool s_ms_has_game, s_ms_new_record, s_ms_result_saved;
```

Initialize `app_menu_view`, `gamepad_view`, and `ms_view`, then activate the menu after `gamepad_hid_start` succeeds and best times are loaded.

- [ ] **Step 2: Fan out keys by mode**

- Menu: Up/Down changes `s_menu_selected`; OK enters gamepad or Minesweeper; long OK does nothing.
- Gamepad: call `gamepad_ui_key`; if `action.menu`, switch to menu; if `action.send`, send the BLE command.
- Minesweeper connection page: Up/Down selects; OK connects or refreshes; long OK enters the menu; connection success automatically opens the difficulty page.
- Minesweeper difficulty: Up/Down selects; OK resumes or starts; long OK enters menu.
- Minesweeper game: OK short toggles pause; long OK enters menu.

- [ ] **Step 3: Fan out controller input**

Every app tick while in Minesweeper game:

```c
bool ready = gamepad_ui_ready(&s_ui);
uint32_t buttons = ready && s_ui.decoded ? s_ui.input.buttons : 0;
uint8_t dir = ready ? gamepad_ui_dpad(&s_ui) : 0;
int dx = gamepad_ui_axis(&s_ui, 0, 100);
int dy = gamepad_ui_axis(&s_ui, 1, 100);
if (dx < -30) dir |= 8; else if (dx > 30) dir |= 4;
if (dy < -30) dir |= 1; else if (dy > 30) dir |= 2;
ms_action_t action = ms_input(&s_ms, buttons, dir, now);
if (action == MS_ACTION_BACK) { /* pause, show difficulty, keep game */ }
```

On win, compute seconds; if no best or shorter, save via `ms_store_save` and set `s_ms_new_record`.

- [ ] **Step 4: Update the active view**

```c
if (s_mode == APP_MODE_MENU) app_menu_view_update(s_menu_selected, s_battery, gamepad_ui_ready(&s_ui));
else if (s_mode == APP_MODE_GAMEPAD) gamepad_view_update(&s_ui, s_battery, now);
else ms_view_render(s_ms_page, &s_ms, s_ms_selected, s_best, s_ms_has_game,
                    s_ms_new_record, s_battery, now, gamepad_ui_ready(&s_ui));
```

- [ ] **Step 5: Handle disconnect**

If the controller is not ready while in a Minesweeper game, pause the game and pass `connected=false` to the view. OK opens the Minesweeper connection page; long OK enters the menu. The game remains in memory.

- [ ] **Step 6: Build and run the static gate**

```bash
idf.py build
./tools/validate.sh --static
```

Expected: build complete and `Host tests: PASS`.

- [ ] **Step 7: Commit**

```bash
git add main/main.c main/CMakeLists.txt
git commit -m "feat(minesweeper): integrate menu, modes, and controller input"
```

---

### Task 8: Full gate and device verification

- [ ] **Step 1: Run the complete gate**

```bash
./tools/validate.sh
```

Expected: `Host tests: PASS`, `Firmware build: PASS`.

- [ ] **Step 2: Flash and verify**

Flash app-only to the device, then verify the device matrix from the spec:

1. Main menu and gamepad status.
2. Gamepad "Back to main menu" row.
3. Minesweeper connection page appears without a controller; scan, refresh, show-all, and connect work.
4. Difficulty page and best times.
5. Easy game: first-click safety, cursor/repeat, A/B/X/Y, timer, mine count.
6. Pause/resume, `-` difficulty with resume row, long OK menu.
7. Win/lose overlay, restart, best-time persistence across reboot.
8. Disconnect pauses; reconnect resumes.
9. All three boards fit; hard-mode legibility; no missing glyphs.
10. Several minutes of play without watchdog reset or memory exhaustion.

- [ ] **Step 3: Report**

```text
Build: PASS / FAIL / NOT RUN
Host tests: PASS / FAIL / NOT RUN
Device tests: PASS / FAIL / NOT RUN
Unverified: remaining board, instrument, or user checks
```

---

## Self-Review

- Spec coverage: main menu, gamepad row, three difficulties, first-click safety, reveal/flag/chord, timer, pause, resume, best times, disconnect handling, custom board drawing, Chinese fonts, host tests, build gate, device matrix.
- Placeholder scan: each task names exact files, interfaces, commands, expected results, and commit messages. The board draw and input paths show concrete code.
- Type consistency: `ms_game_t`, `ms_level_t`, `ms_status_t`, `ms_action_t`, `ms_view_page_t`, `ui_action_t.menu`, and `gamepad_ui_ready()` are used consistently across tasks.
