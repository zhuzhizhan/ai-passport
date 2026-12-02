<p align="right">
  <a href="2026-12-02-jump-adventure.zh_CN.md">简体中文</a> · <strong>English</strong>
</p>

# Jump Adventure Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Add an original three-level side-scrolling platformer to the gamepad firmware, playable with the BLE controller, with coins, enemies, springs, moving platforms, checkpoints, lives, a goal, and best times.

**Architecture:** Add a pure fixed-point platformer module, compact level descriptors expanded into a mutable tile buffer, a thin NVS best-time store, and a jump view with connection, level-select, and game pages. Extend the main menu to three items and add a `APP_MODE_JUMP` input fan-out.

**Tech Stack:** ESP-IDF 5.5.3, ESP32-C3, LVGL 9.5, NimBLE, NVS, FreeRTOS, host C tests, Python gates.

## Global Constraints

- No Nintendo characters, names, levels, music, or artwork. Use original geometric pixel art.
- Do not change `components/bsp`, `bsp_pins.h`, or `partitions.csv`.
- Do not break gamepad, Minesweeper, bonding, or raw diagnostics.
- All LVGL access outside the LVGL task must hold `bsp_lvgl_lock()`.
- BLE and button callbacks only enqueue.
- One LVGL draw object for the play area; no per-tile or per-entity objects.
- Fixed 16 ms physics; render about 30 FPS.
- Chinese copy must be covered by fonts and `tools/check_glyphs.py`.
- Do not edit `docs/CHANGELOG*`.
- Exact Chinese UI copy is normative in the paired `zh_CN` plan; this English plan stays CJK-free.

---

## File Structure

- `main/jump_game.c/.h` — fixed-point physics, collision, entities, level runtime.
- `main/jump_levels.c/.h` — three original level descriptors.
- `main/jump_store.c/.h` — NVS best times.
- `main/jump_view.c/.h` — connection, level select, game, overlays.
- `main/app_menu_view.c/.h` — extend to three items.
- `main/main.c` — add `APP_MODE_JUMP` and input fan-out.
- `main/gamepad_text.h` — new Chinese copy.
- `tests/test_jump_game.c` — host tests.
- `tools/validate.sh` — add the host test.
- `main/CMakeLists.txt` — add new sources.

---

### Task 1: Pure platformer module and host tests

**Files:**
- Create: `main/jump_game.h`, `main/jump_game.c`
- Create: `tests/test_jump_game.c`
- Modify: `tools/validate.sh`

**Interfaces:**
- Produces `jg_tile_t`, `jg_level_t`, `jg_game_t`, `jg_rect_t`, `jg_point_t`, `jg_enemy_spawn_t`, `jg_mover_spawn_t`.
- Produces `jg_start`, `jg_restart`, `jg_toggle_pause`, `jg_step`, `jg_elapsed_ms`, `jg_remaining_lives`.
- Constants: 16 px tiles, 80x15 levels, player 10x14, walk 1.0, run 1.6, jump -4.5, gravity 0.20, max fall 6.0, spring -6.0, enemy 0.5, mover 0.5.

- [ ] **Step 1: Create the public header**

```c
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
} jg_tile_t;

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
    uint8_t level;
    uint8_t width, height;
    uint8_t tiles[JG_MAX_TILES];
    jg_player_t player;
    jg_enemy_t enemies[JG_MAX_ENEMIES];
    uint8_t enemy_count;
    jg_mover_t movers[JG_MAX_MOVERS];
    uint8_t mover_count;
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
void jg_step(jg_game_t *g, uint32_t buttons, uint8_t dir, uint32_t now);
uint32_t jg_elapsed_ms(const jg_game_t *g, uint32_t now);
int jg_remaining_lives(const jg_game_t *g);
```

- [ ] **Step 2: Write the failing host test**

Create `tests/test_jump_game.c` covering:

```c
#include "jump_game.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void tick(jg_game_t *g, uint32_t buttons, uint8_t dir, uint32_t now)
{
    jg_step(g, buttons, dir, now);
}

static void test_start_and_gravity(void)
{
    jg_game_t g;
    jg_start(&g, 0, 1000);
    assert(g.level == 0 && g.lives == 3);
    assert(g.coins == 0 && g.score == 0);
    int32_t y0 = g.player.y;
    for (int i = 0; i < 5; ++i) tick(&g, 0, 0, 1000 + (uint32_t)(i + 1) * 16);
    assert(g.player.y > y0);
    assert(!g.player.on_ground);
}

static void test_jump_and_run(void)
{
    jg_game_t g;
    jg_start(&g, 0, 0);
    for (int i = 0; i < 40 && !g.player.on_ground; ++i)
        tick(&g, 0, 0, (uint32_t)(i + 1) * 16);
    assert(g.player.on_ground);
    int32_t x0 = g.player.x;
    tick(&g, 1u << 0, 4, 1000);
    tick(&g, 1u << 0, 4, 1016);
    assert(g.player.x > x0);
    assert(g.player.vy < 0);
}

int main(void)
{
    test_start_and_gravity();
    test_jump_and_run();
    puts("Jump tests passed");
    return 0;
}
```

Add further cases for collisions, coins, enemies, springs, movers, checkpoints, goal, pause, and death as implementation progresses.

- [ ] **Step 3: Run the test and confirm failure**

```bash
cc -std=c11 -Wall -Wextra -Werror -Imain tests/test_jump_game.c main/jump_game.c -o /tmp/test_jump_game
```

Expected: missing `jump_game.c`.

- [ ] **Step 4: Implement the runtime**

Implement:

1. Fixed-point helpers: `FP_ONE 65536`, speed/gravity constants.
2. `jg_start`: copy level rectangles/points into `tiles[]`, spawn enemies/movers, set checkpoint, reset lives/score/timer.
3. `solid()` including `JG_SOLID`, `JG_PLATFORM`, `JG_SPRING`.
4. `move_x` and `move_y` with tile and moving-platform AABB collision; springs bounce; `on_mover` set when landing on a mover.
5. Mover update with ping-pong and carry delta for a standing player.
6. Enemy patrol with wall/ledge turn; stomp and side contact.
7. Coin/checkpoint/goal/spike overlap.
8. Jump with variable height cut; A edge detection; B run; Y restart; `+` pause.
9. Death/lives/respawn/game-over; pause time exclusion.
10. `revision++` on every visible change.

- [ ] **Step 5: Run tests and add more cases**

Run:

```bash
cc -std=c11 -Wall -Wextra -Werror -Imain tests/test_jump_game.c main/jump_game.c -o /tmp/test_jump_game
/tmp/test_jump_game
```

Expected: `Jump tests passed`.

- [ ] **Step 6: Add to the static gate and commit**

Add to `tools/validate.sh`:

```bash
    "${CC:-cc}" -std=c11 -Wall -Wextra -Werror -Imain \
        tests/test_jump_game.c main/jump_game.c \
        -o "${test_dir}/test_jump_game"
    "${test_dir}/test_jump_game"
```

```bash
git add main/jump_game.c main/jump_game.h tests/test_jump_game.c tools/validate.sh
git commit -m "feat(jump): add fixed-point platformer runtime with host tests"
```

---

### Task 2: Level descriptors

**Files:**
- Create: `main/jump_levels.c`, `main/jump_levels.h`
- Modify: `main/jump_game.c` to consume `jg_levels`

- [ ] **Step 1: Define three 80x15 level descriptors**

Use tile rectangles for ground/platforms/springs/spikes and point lists for coins, checkpoints, goal, enemies, and movers. Level 1 has small gaps and two enemies; Level 2 adds more platforms and a mover; Level 3 has tighter jumps, more enemies, and two movers. Keep spawn, checkpoint, and goal reachable.

- [ ] **Step 2: Add a level-parse host test**

In `tests/test_jump_game.c`, assert each level has:

```c
assert(jg_levels[i].width == 80 && jg_levels[i].height == 15);
assert(jg_levels[i].spawn_x < jg_levels[i].width);
assert(jg_levels[i].goal_count == 1);
assert(jg_levels[i].checkpoint_count >= 1);
```

Start each level and assert the player spawn is not inside a solid tile and the tile buffer contains the expected goal.

- [ ] **Step 3: Build and commit**

```bash
idf.py build
git add main/jump_levels.c main/jump_levels.h main/jump_game.c tests/test_jump_game.c
git commit -m "feat(jump): add three original level descriptors"
```

---

### Task 3: NVS best times

**Files:**
- Create: `main/jump_store.c/.h`
- Modify: `main/CMakeLists.txt`

**Interfaces:**
- `void jg_store_load_all(uint32_t best[JG_LEVEL_COUNT]);`
- `esp_err_t jg_store_save(uint8_t level, uint32_t seconds);`
- Namespace `iine_app`, keys `jp_1`, `jp_2`, `jp_3`.

- [ ] **Step 1: Implement the store** with `nvs_open`, `nvs_get_u32`, `nvs_set_u32`, `nvs_commit`; failures return errors or leave zeros; never erase the namespace.
- [ ] **Step 2: Add source and build** with `idf.py build`.
- [ ] **Step 3: Commit** with `feat(jump): persist best level times`.

---

### Task 4: Chinese copy and fonts

**Files:**
- Modify: `main/gamepad_text.h`
- Regenerate fonts under `assets/fonts`
- Modify asset READMEs if the coverage note changes

- [ ] **Step 1: Add the exact Chinese copy from the zh_CN plan Task 4** using macros such as `TXT_JUMP_MENU`, `TXT_JUMP_TITLE`, `TXT_JUMP_LEVEL1`, `TXT_JUMP_LEVEL2`, `TXT_JUMP_LEVEL3`, `TXT_JUMP_RESUME`, `TXT_JUMP_BEST`, `TXT_JUMP_COINS`, `TXT_JUMP_LIVES`, `TXT_JUMP_TIME`, `TXT_JUMP_PAUSED`, `TXT_JUMP_CLEAR`, `TXT_JUMP_GAME_OVER`, `TXT_JUMP_NEW_RECORD`, `TXT_JUMP_FOOTER_GAME`, `TXT_JUMP_FOOTER_GAME2`.
- [ ] **Step 2: Regenerate and check**

```bash
python3 tools/generate_gamepad_fonts.py
python3 tools/check_glyphs.py
```

- [ ] **Step 3: Build and commit** with `feat(jump): add Chinese copy and refresh fonts`.

---

### Task 5: Jump view

**Files:**
- Create: `main/jump_view.c/.h`
- Modify: `main/CMakeLists.txt`

**Interfaces:**
- `typedef enum { JUMP_VIEW_CONNECT, JUMP_VIEW_LEVELS, JUMP_VIEW_GAME } jump_view_page_t;`
- `void jump_view_init(void);`
- `void jump_view_activate(void);`
- `void jump_view_render(jump_view_page_t page, const jg_game_t *game, unsigned level_selected, const gamepad_ui_t *pad, unsigned connect_selected, const uint32_t best[JG_LEVEL_COUNT], bool has_run, bool new_record, int battery, uint32_t now, bool connected);`

**Layout:**

| Element | Position |
| --- | --- |
| HUD | y=0..40; coins left, lives center-left, time center-right, battery right |
| Play area | x=0, y=40, 240x240 |
| Footer line | y=280; hints at 284 and 302 |
| Level rows | x=14, y=72 + i*56, 212x48 |
| Overlay | 20,92,200x120 |

- [ ] **Step 1: Implement the custom draw**

Draw the sky, visible 15x15 tiles, coins, springs, enemies, movers, checkpoint, goal, and player. Use `lv_draw_rect` and small rectangles for the original character and entities. Camera x is `clamp(player_x - 120, 0, width*16-240)`; y stays 0 because levels are 240 px tall. Invalidate once per render.

- [ ] **Step 2: Implement connection, level select, game pages and overlays** for pause, clear, game over, and disconnect. Reuse `gamepad_ui_visible` and `gamepad_ui_display_name` for the connection page.

- [ ] **Step 3: Build and commit** with `feat(jump): add platformer screens and custom draw`.

---

### Task 6: Main menu and app integration

**Files:**
- Modify: `main/app_menu_view.c/.h`, `main/main.c`, `main/CMakeLists.txt`

- [ ] **Step 1: Extend the menu to three items** with the third card "Jump Adventure"; adjust card heights/positions and selection wrap.
- [ ] **Step 2: Add `APP_MODE_JUMP` and jump state**:
  - `jg_game_t s_jump`, `jump_view_page_t s_jump_page`, `unsigned s_jump_selected`, `unsigned s_jump_connect_selected`, `uint32_t s_jump_best[JG_LEVEL_COUNT]`, `bool s_jump_has_run`, `s_jump_new_record`, `s_jump_result_saved`, `s_jump_disconnected`.
  - Entering Jump with no ready controller opens its connection page; ready enters level select.
  - Connection success auto-enters level select; connect page supports refresh and show-all.
  - Level select: Up/Down, OK start/resume, long OK menu.
  - Game: A/B/Y/+ from controller; badge OK pause; `-` level select; long OK menu.
  - Every render tick, derive buttons/dir from `gamepad_ui`, call `jg_step`, save best time on completion.
  - Disconnect pauses and shows the overlay; OK opens the jump connection page.
- [ ] **Step 3: Use a 32 ms app tick in Jump gameplay** (two 16 ms physics steps per loop) while keeping 50 ms for other modes.
- [ ] **Step 4: Build, run static gate, commit** with `feat(jump): integrate Jump Adventure into the app`.

---

### Task 7: Full gate and device verification

- [ ] **Step 1: Run `./tools/validate.sh`**; expect host tests and firmware build PASS.
- [ ] **Step 2: Flash app-only and verify the device matrix** from the spec:
  1. Third menu item and connection page.
  2. Scan/connect and auto level select.
  3. Three levels and best times.
  4. Movement, jump, run, restart, pause, level select, exit.
  5. Coins, enemies, stomp/side damage, springs, movers, checkpoints, pits, goal.
  6. Completion overlay and best-time persistence across reboot.
  7. Disconnect pause and reconnect.
  8. Layout and readability; several minutes of play.
- [ ] **Step 3: Report**

```text
Build: PASS / FAIL / NOT RUN
Host tests: PASS / FAIL / NOT RUN
Device tests: PASS / FAIL / NOT RUN
Unverified: remaining board, instrument, or user checks
```

---

## Self-Review

- Spec coverage: original content, three levels, connection page, physics, coins, enemies, springs, movers, checkpoints, lives, goal, best times, pause, disconnect, HUD, tests, gates, device matrix.
- Placeholder scan: each task names exact files, interfaces, commands, expected results, and commit messages. The core header, runtime rules, and view layout are concrete.
- Type consistency: `jg_game_t`, `jg_level_t`, `jump_view_page_t`, `gamepad_ui_t`, and `gamepad_ui_ready` are used consistently across tasks.


---

## Enhancement: Mario-style blocks and shield

- Add tile types for breakable brick, item block, used block, and solid pipe.
- Hitting a brick from below breaks it and awards 50 points.
- Hitting an item block from below converts it to a used block and releases a shield power-up.
- The shield absorbs one enemy side hit or spike hit and is shown in the HUD.
- Add the new tiles to all three levels and draw the power-up entity.
- Extend `tests/test_jump_game.c` with brick break, item release, shield pickup, and shield absorption cases.


## Enhancement: double jump

- Add one air jump after leaving the ground.
- Reset the air jump on landing and on a successful stomp.
- Use the same jump velocity as the ground jump.
- Extend `tests/test_jump_game.c` with ground jump -> air jump -> no third jump -> landing reset.
