<p align="right">
  <a href="2026-12-02-minesweeper-design.zh_CN.md">简体中文</a> · <strong>English</strong>
</p>

# Minesweeper with Gamepad Control Design

- Date: 2026-12-02
- Status: approved design, ready for implementation planning
- Depends on: the IINE L1241 gamepad application in the same branch

## 1. Summary

Add a Minesweeper application to the existing dedicated gamepad firmware. A new main menu offers "Gamepad Test" and "Minesweeper". Minesweeper has three fixed difficulties, uses the connected BLE controller for cursor movement and actions, supports pause and best times, and keeps the gamepad host running in the background.

The exact Simplified Chinese UI copy is normative in the linked `zh_CN` document. This English document describes behavior and uses English labels only.

## 2. Context

The current firmware boots directly into the gamepad workflow: device list, connection, live input, raw diagnostics, bonding, and manual reconnect. It has a pure `gamepad_ui` state machine, a LVGL view, and a single app task that owns UI state and BLE commands.

Minesweeper adds a second application without coupling game rules to BLE or LVGL:
- game logic must be host-testable;
- the board must fit 240x320 without hundreds of LVGL objects;
- controller input already exists as decoded button/axis/dpad state;
- the controller connection must survive switching between game and gamepad screens.

## 3. Decisions

| Topic | Decision |
| --- | --- |
| Entry | New main menu with Gamepad Test and Minesweeper. |
| Gamepad requirement | Minesweeper has its own scan/select/pair connection page; without a ready controller it opens this page. |
| Difficulty | Three fixed levels: Easy 9x9/10 mines, Medium 12x12/25, Hard 16x16/40. |
| Controller mapping | D-pad or left stick moves; A reveals; B flags; X chords; Y restarts. |
| Pause/back | `+` or badge OK short press pauses; `-` returns to the difficulty page; badge OK long press returns to the main menu. |
| Board rendering | One LVGL object with a `DRAW_MAIN` callback; no per-cell objects. |
| First click | Always safe; mines are placed after the first reveal, excluding the clicked cell and its neighbors. |
| Timer/mine count | Shown during play; timer starts on first reveal and stops on result. |
| Results | Win/lose overlay with time, restart, difficulty, and exit hints. |
| Best times | Per-difficulty seconds stored in NVS and shown on the difficulty page and win overlay. |
| Pause | Hides the board, stops the timer, and keeps the current game. |
| Resume | Returning with `-` keeps the game; the difficulty page shows a resume row. |
| Gamepad menu return | Add a "Back to main menu" row at the end of the device list. |
| Fonts | Extend the existing Chinese copy and regenerate the bundled LVGL fonts. |

## 4. Architecture and files

```text
main/
  minesweeper.c/.h          pure game rules, cursor, timer, input edges/repeat
  minesweeper_store.c/.h    NVS best-time load/save
  minesweeper_view.c/.h     difficulty, game, pause, result, disconnect pages
  app_menu_view.c/.h        main menu
  app_ui.c/.h               shared LVGL helpers for the new views
  main.c                    top-level mode, queues, input fan-out, NVS cache
  gamepad_ui.c/.h           add ready helper and "back to menu" action
  gamepad_view.c/.h         add activate hook and menu row rendering
  CMakeLists.txt            add new sources
```

The existing gamepad view, protocol port, BLE host, and IINE link keep their responsibilities.

## 5. Top-level modes and data flow

```text
APP_MODE_MENU
APP_MODE_GAMEPAD
APP_MODE_MINESWEEPER

NimBLE host task --BLE event--> app queue --> gamepad_ui_event()
                                                  |
every 50 ms tick --> minesweeper_input(buttons, dpad+stick, now)
                                                  |
                                        active view update
                                                  |
                                           bsp_lvgl_lock()
```

- BLE events always update `gamepad_ui`, regardless of the active mode.
- The app task is the sole owner of mode, menu selection, game state, and best-time cache.
- Minesweeper reads controller state every 50 ms so held directions repeat and button edges are stable.
- View updates hold `bsp_lvgl_lock()` outside the LVGL task.
- The controller connection is not stopped when entering Minesweeper.

## 6. Game logic

### 6.1 Levels

| Level | Board | Mines | Cell size |
| --- | --- | --- | --- |
| Easy | 9x9 | 10 | 24 px |
| Medium | 12x12 | 25 | 18 px |
| Hard | 16x16 | 40 | 13 px |

Maximum board storage is 16x16. Cell state, mine flag, and adjacent count use fixed arrays of at most 256 entries each.

### 6.2 Board lifecycle

- Start with an empty board, cursor centered, timer at zero, status playing.
- Mines are placed on the first reveal.
- First reveal excludes the clicked cell and its eight neighbors from mine placement. If the safe set is too small, fall back to excluding only the clicked cell.
- Mine placement uses an internal xorshift PRNG seeded by the app (`esp_random()`); host tests pass fixed seeds.
- Adjacent counts are computed after placement.

### 6.3 Actions

- Reveal: ignore revealed or flagged cells; a mine loses; a zero cell flood-reveals neighbors.
- Flag: toggles a flag on hidden cells only; remaining mines is total mines minus flags.
- Chord: only on a revealed numbered cell with adjacent flag count equal to the number; reveals all non-flagged hidden neighbors; a mine loses.
- Win: all non-mine cells revealed; remaining mines are auto-flagged; timer stops.
- Lose: reveal all mines for display and mark wrong flags.

### 6.4 Timer and pause

- Timer starts at the first reveal and stops at win/lose.
- `+` or badge OK short press toggles pause. Paused time is excluded.
- Pausing hides the board behind an overlay.
- `-` pauses and returns to the difficulty page while keeping the game.
- The difficulty page shows a "Resume current game" row when a game is retained.
- Y restarts the current difficulty with a new seed.
- Badge OK long press returns to the main menu; the game remains retained.

### 6.5 Controller input

- Direction source: D-pad or left stick with a deadzone.
- Direction repeat: immediate on a new direction, then after about 250 ms, then every 90 ms while held.
- Button edges: A=bit0, B=bit1, X=bit2, Y=bit3, `-`=bit8, `+`=bit9, following the existing `hid_input_state_t` button mapping.
- Paused or finished games ignore board actions except pause/resume, restart, and back.

## 7. UI design

### 7.1 Main menu

- Title "FoloToy", battery top-right.
- Two cards: "Gamepad Test" and "Minesweeper".
- Selected card is blue; a small line shows controller connected or disconnected.
- Up/Down selects; OK enters.

### 7.2 Gamepad mode

- Existing device list, connecting, live, raw, and unpair pages keep their layout.
- Device list gains a final "Back to main menu" row; Up/Down selects it; OK returns.
- Long OK on a saved device still opens unpair confirmation.
- Long OK on live still disconnects to the device list.
- Entering gamepad mode while connected shows the live page.

### 7.3 Minesweeper entry

- Without a ready controller: open the Minesweeper connection page with scan results, pairing hints, a refresh row, and a show-all filter.
- Up/Down selects; OK connects or refreshes; long OK returns to the menu.
- Connection success automatically returns to the difficulty page.
- Difficulty page: three rows with level, board, mines, and best time; a resume row appears when a game is retained.
- Up/Down selects; OK starts or resumes; long OK returns to the menu.

### 7.4 Game page

- Header: "Minesweeper - <level>" plus badge playing/paused/won/lost.
- Status line: elapsed seconds and remaining mines.
- Board colors: hidden pale blue-gray, revealed light, numbers colored 1-8, flag `F`, mine `*`, wrong flag `X`, cursor yellow outline.
- Footer hints: A reveal, B flag, X chord, Y restart; `+` pause, `-` difficulty, long OK exit.
- Pause overlay: "Paused" plus resume hint.
- Result overlay: "Won"/"Lost", elapsed time, "New record" when applicable, restart/difficulty/exit hints.
- Disconnect overlay: "Gamepad disconnected", OK opens the Minesweeper connection page, long OK returns to the menu.

## 8. Persistence

- NVS namespace `iine_app`.
- Keys `ms_easy`, `ms_medium`, `ms_hard` hold best times in seconds.
- Load after NVS is available; failures show no best time and log a warning.
- Save only on a win that beats the stored time; update the cache immediately.
- Do not erase or migrate unrelated NVS data.

## 9. Error handling

| Condition | Behavior |
| --- | --- |
| No ready controller at Minesweeper entry | Minesweeper connection page; OK connects or refreshes; long OK returns to the menu. |
| Controller disconnects during play | Auto-pause; show disconnect overlay; OK opens the Minesweeper connection page; keep game. |
| Reconnect after disconnect | Connection page automatically returns to difficulty; resume row restores the game. |
| NVS read/write failure | Ignore best time; log warning; game continues. |
| Invalid move/action | No state change. |
| Cursor out of bounds | Clamp to board edges. |
| Board draw invalidated | Redraw only when state or cursor revision changes. |
| Game state arrays full | Fixed level sizes prevent overflow. |

## 10. Out of scope

- Custom board sizes, mine counts, or campaign progression.
- Question-mark marks, auto-solver, hints, or undo.
- Multiplayer or network play.
- USB HID bridging.
- Changing the BSP, pins, partitions, or existing gamepad protocol behavior.

## 11. Testing and validation

### 11.1 Host tests

Add `tests/test_minesweeper.c` to `./tools/validate.sh --static`:

- level sizes and mine counts;
- first-click safety and adjacency;
- flood reveal;
- flag toggle and remaining count;
- chord success and loss;
- win, lose, restart;
- pause/resume elapsed time;
- cursor clamping;
- button edge detection and direction repeat;
- deterministic seeds and invalid-input stability.

Regenerate fonts after adding Chinese copy and run `tools/check_glyphs.py`.

### 11.2 Build gate

- `./tools/validate.sh --static`
- `./tools/validate.sh --firmware`
- `./tools/validate.sh`

### 11.3 Device matrix

1. Main menu shows both entries and controller status.
2. Gamepad device list has "Back to main menu"; existing connect/unpair flows still work.
3. Minesweeper without a controller opens its own connection page; scan, refresh, show-all, and connect work.
4. L1241 connects; difficulty page shows three levels and best times.
5. Easy game: first-click safety, cursor/repeat, A/B/X/Y, timer, mine count.
6. Pause/resume, `-` to difficulty with resume row, long OK to menu.
7. Win/lose overlay, restart, best-time persistence across reboot.
8. Disconnect during play pauses; reconnect and resume.
9. All three boards fit; hard-mode numbers/flags are legible; no missing glyphs.
10. Several minutes of play cause no watchdog reset or obvious memory exhaustion.

### 11.4 Delivery report

```text
Build: PASS / FAIL / NOT RUN
Host tests: PASS / FAIL / NOT RUN
Device tests: PASS / FAIL / NOT RUN
Unverified: remaining board, instrument, or user checks
```

## 12. Acceptance criteria

- Main menu switches between gamepad and Minesweeper without stopping BLE.
- Minesweeper requires a ready controller and uses it for movement and actions.
- Three difficulties are playable and fit the screen.
- First click is safe; win/lose, pause, restart, and best times work.
- Disconnect during play is recoverable.
- Static gate, firmware build, host tests, and device matrix pass as reported.

## 13. Risks

- **Memory:** custom board drawing avoids per-cell objects; keep one board object and a small fixed game state.
- **Input feel:** 50 ms sampling and repeat timings need device confirmation.
- **Hard-mode legibility:** 13 px cells rely on Montserrat 14; verify on device.
- **NVS namespace shared with bond metadata:** use distinct keys and never erase the namespace.
- **Controller mapping:** L1241 is verified; generic HID button mapping remains device-unverified.
