<p align="right">
  <a href="2026-12-02-jump-adventure-design.zh_CN.md">简体中文</a> · <strong>English</strong>
</p>

# Jump Adventure: Original Platformer Design

- Date: 2026-12-02
- Status: approved design, ready for implementation planning
- Depends on: the IINE L1241 gamepad application and the existing main menu

## 1. Summary

Add an original side-scrolling platform game, "Jump Adventure", as a third application. It uses the connected BLE controller, has three original levels, coins, patrolling enemies, springs, moving platforms, checkpoints, lives, a goal flag, and per-level best times. It uses original geometric pixel art drawn with LVGL primitives; it does not copy Nintendo characters, levels, music, or artwork.

The exact Simplified Chinese UI copy is normative in the linked `zh_CN` document. This English document stays CJK-free.

## 2. Context

The firmware already has:
- a gamepad host with scan/connect/pair and decoded input;
- a top-level menu with Gamepad Test and Minesweeper;
- a pure game module and custom-draw board for Minesweeper;
- NVS-persisted best times and an independent in-game connection page.

Jump Adventure follows the same patterns: pure host-tested game logic, one LVGL draw object for the play area, and a game-specific connection page.

## 3. Decisions

| Topic | Decision |
| --- | --- |
| Content | Original platformer; no copyrighted Nintendo assets, names, levels, or music. |
| Entry | Third main-menu item "Jump Adventure". |
| Levels | Three original levels, 80x15 tiles, 16 px tiles, increasing difficulty. |
| View | 240x240 play area, 15x15 visible tiles, horizontal camera follow. |
| HUD | Top 40 px for coins, lives, time, battery; bottom 40 px for control hints. |
| Rendering | One LVGL object with a `DRAW_MAIN` callback; no per-tile or per-entity objects. |
| Physics | Fixed 16 ms steps, 16.16 fixed-point; render about 30 FPS. |
| Movement | D-pad or left stick; A jump; B run; Y restart. |
| Pause/back | `+` or badge OK pauses; `-` returns to level select; badge OK long press returns to the main menu. |
| Controller | Game-specific scan/select/pair connection page; auto-enter level select on success. |
| Lives | Three lives per level; death respawns at the last checkpoint. |
| Checkpoints | Touching a checkpoint updates the respawn point. |
| Enemies | Patrol walkers; stomp to defeat; side contact costs a life. |
| Springs | Bounce the player higher. |
| Moving platforms | Horizontal or vertical ping-pong; carry a standing player. |
| Goal | Touching the goal flag completes the level. |
| Mario-style mechanics | Breakable bricks, item blocks that release a shield power-up, used blocks, and solid green pipes; no pipe warps. |
| Results | Completion and game-over overlays with time, coins, score, and next actions. |
| Best times | Per-level seconds stored in NVS and shown on level select and results. |
| Disconnect | Auto-pause; OK opens the game connection page; progress is retained. |

## 4. Architecture and files

```text
main/
  jump_game.c/.h       pure physics, collision, entities, level runtime
  jump_levels.c/.h     three original level maps and spawn tables
  jump_store.c/.h      NVS best times for three levels
  jump_view.c/.h       connection, level select, game, overlays
  app_menu_view.c/.h   extend to three menu items
  main.c               add APP_MODE_JUMP and input fan-out
  gamepad_text.h       new Chinese copy
  CMakeLists.txt       add new sources
```

The existing gamepad host, Minesweeper module/view, and BSP stay unchanged.

## 5. World, tiles, and levels

- Tile size: 16 px.
- Level size: 80 columns x 15 rows (1280x240 px).
- Play area: 240x240 px at screen y=40; camera follows the player horizontally and clamps to the level.
- Tile chars:
  - `.` empty
  - `#` solid ground/brick
  - `=` solid platform
  - `o` coin
  - `S` spring
  - `C` checkpoint
  - `G` goal
  - `^` spike
  - `E` enemy spawn
  - `P` player spawn
- At level start, the map is copied into a mutable tile buffer; spawn markers become empty tiles. Enemy and moving-platform spawn tables are stored separately in flash.
- Levels are authored as compact tile rectangles plus point lists (coins, checkpoints, goal, enemies, moving platforms) in `jump_levels.c`, then expanded into the runtime tile buffer at start.
- Additional gameplay tiles: breakable brick, item block, used block, and solid pipe. Hitting a brick from below breaks it (+50 score); hitting an item block from below converts it to a used block and releases a shield power-up. The shield absorbs one enemy or spike hit.

## 6. Physics and runtime

- Fixed step: 16 ms.
- Fixed-point: 16.16 signed integers.
- Player hitbox: 10x14 px.
- Walk speed: 1.0 px/step; run speed: 1.6 px/step.
- Jump velocity: -4.5 px/step; gravity: 0.20 px/step; max fall: 6.0 px/step.
- Releasing A while rising cuts upward velocity for variable jump height.
- Double jump: one extra jump is available after leaving the ground; it resets on landing or a successful stomp. The second jump uses the same upward velocity.
- Horizontal movement: direct target velocity from direction and run state.
- Collision: move X, resolve solid tiles and moving platforms; move Y, resolve and set ground state.
- Spring: landing sets a higher upward velocity (about -6.0 px/step).
- Coins: collect on overlap, increment coins and score, clear the tile.
- Spikes and falling below the level cost a life.
- Enemy: 8x12 px patrol body at about 0.5 px/step; turns at walls or ledges; stomp kills and bounces the player; side contact costs a life.
- Moving platform: horizontal or vertical ping-pong between bounds at about 0.5 px/step; a player standing on top is carried by the platform delta.
- Checkpoint: touching updates the respawn position; the level start is the initial respawn.
- Goal: touching completes the level and stops the timer.
- Lives: three per level; death respawns at the checkpoint; zero lives triggers game over.
- Score: coins add 100 each; stomped enemies add 200 each.

## 7. UI and navigation

### 7.1 Main menu
- Three cards: Gamepad Test, Minesweeper, Jump Adventure.
- Up/Down selects; OK enters; footer remains "Up/Down select, OK enter".
- Controller connected status remains visible.

### 7.2 Connection page
- Same behavior as Minesweeper's page: scan list, pairing hint, refresh row, show-all filter.
- Up/Down selects; OK connects or refreshes; long OK returns to the main menu.
- Connection success auto-enters level select.

### 7.3 Level select
- Three level rows with name and best time, plus a "Resume current level" row when a run is retained.
- Up/Down selects; OK starts or resumes; long OK returns to the main menu.
- If the controller disconnects, switch to the connection page.

### 7.4 Game screen
- HUD: coins, lives, elapsed time; battery top-right.
- Play area: sky background, tiles, coins, springs, enemies, moving platforms, checkpoint, goal, player.
- Player is an original small character drawn with rectangles (body, head, eyes, scarf).
- Enemies are original simple walkers; coins are circles; goal is a flag; checkpoint is a smaller flag.
- Pause overlay: "Paused" and resume hint.
- Completion overlay: "Level clear", time, coins, score, "New record" when applicable, next-level/restart/level-select/exit hints.
- Game-over overlay: "Game over", restart/level-select/exit hints.
- Disconnect overlay: "Gamepad disconnected", OK opens the connection page, long OK exits.

### 7.5 Controls
- D-pad or left stick left/right: move.
- A: jump; hold for a higher jump, release to cut.
- B: run.
- Y: restart level.
- `+` or badge OK short: pause/resume.
- `-`: level select.
- Badge OK long: main menu.
- In menus, badge Up/Down selects, OK confirms, long OK backs out.

## 8. Persistence

- NVS namespace `iine_app`.
- Keys `jp_1`, `jp_2`, `jp_3` store best completion times in seconds.
- Load when NVS is available; display no best time on failure.
- Save only when a completion beats the stored time; update the cache immediately.
- Never erase or migrate unrelated NVS data.

## 9. Error handling

| Condition | Behavior |
| --- | --- |
| No ready controller | Game-specific connection page. |
| Controller disconnects during play | Auto-pause; show disconnect overlay; keep progress. |
| Reconnect | Connection success returns to level select; a resume row restores a retained run. |
| NVS read/write failure | Ignore best time; log; continue. |
| Invalid level data | Clamp player spawn and tile access; fail level start safely. |
| Player falls or touches hazard | Lose a life; respawn at checkpoint; zero lives ends the run. |
| Pause before completion | Timer excludes paused time. |
| Board draw | Invalidate once per render tick; no per-tile objects. |

## 10. Out of scope

- Nintendo characters, names, levels, music, or art.
- Audio, music, networking, level editor, save slots, or multiple power-up systems.
- Enterable/warp pipes.
- Changing the BSP, pins, or partitions.
- Editing `docs/CHANGELOG*`.

## 11. Testing and validation

### 11.1 Host tests

Add `tests/test_jump_game.c` to `./tools/validate.sh --static`:

- gravity, jump, double jump, variable jump cut, walk/run speeds;
- solid tile collision, ground detection, wall/ceiling stops;
- pit/spike death, lives, checkpoint respawn;
- coin collection and score;
- brick break, item block release, shield pickup, and shield absorbing one hit;
- enemy patrol, stomp, and side damage;
- spring bounce and moving-platform carry;
- goal completion and timer;
- pause time exclusion;
- deterministic input replay with fixed steps.

Regenerate fonts after adding Chinese copy and run `tools/check_glyphs.py`.

### 11.2 Build gate

- `./tools/validate.sh --static`
- `./tools/validate.sh --firmware`
- `./tools/validate.sh`

### 11.3 Device matrix

1. Main menu shows three items; Jump Adventure opens the game connection page when no controller is ready.
2. Connection page scans, refreshes, shows all devices, and connects; success enters level select.
3. Three levels start and show best times.
4. Movement, A jump, B run, Y restart, pause, level select, and long-press exit work.
5. Coins, enemies, stomp/side contact, springs, moving platforms, checkpoints, pits, and goal work.
6. Completion overlay shows time/coins/score; best time persists across reboot.
7. Disconnect pauses; OK opens the connection page; reconnect retains progress.
8. HUD, play area, hints, and overlays fit 240x320; all three levels are readable.
9. Several minutes of play cause no watchdog reset or obvious memory exhaustion.

### 11.4 Delivery report

```text
Build: PASS / FAIL / NOT RUN
Host tests: PASS / FAIL / NOT RUN
Device tests: PASS / FAIL / NOT RUN
Unverified: remaining board, instrument, or user checks
```

## 12. Acceptance criteria

- Original platformer with three levels, playable with the BLE controller.
- Connection, level select, gameplay, pause, results, and best times work.
- No copyrighted Nintendo content.
- Automated gates and the device matrix pass as reported.

## 13. Risks

- **Frame budget:** 30 FPS rendering with a 240x240 custom draw; measure and reduce tile work if needed.
- **Physics feel:** speeds and jump values need device tuning.
- **Moving platforms:** carrying logic must avoid tunneling and jitter.
- **Level completability:** levels must be manually played on device; host tests check mechanics, not level design.
- **Scope:** lives, checkpoints, moving platforms, and springs add test surface; keep each unit small.
