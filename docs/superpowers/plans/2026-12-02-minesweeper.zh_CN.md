<p align="right">
  <strong>简体中文</strong> · <a href="2026-12-02-minesweeper.md">English</a>
</p>

# 扫雷实现计划

> **面向自动化执行者：** 必需子技能：使用 superpowers:subagent-driven-development（推荐）或 superpowers:executing-plans 逐任务执行本计划。步骤使用复选框（`- [ ]`）跟踪。

**目标：** 在手柄专用固件中加入三档扫雷，支持已连接 BLE 手柄操作、暂停、结算、最佳成绩和新的顶层主菜单。

**架构：** 新增纯主机可测的 `minesweeper` 模块、轻量 NVS 最佳成绩存储、新主菜单视图，以及用单个 LVGL `DRAW_MAIN` 回调绘制整个棋盘的扫雷视图。扩展 `gamepad_ui` 的“手柄就绪”判断和“返回主菜单”动作。`main.c` 负责顶层模式和手柄输入分发。

**技术栈：** ESP-IDF 5.5.3、ESP32-C3、LVGL 9.5、NimBLE、NVS、FreeRTOS、主机 C 测试、Python 门禁。

## 全局约束

- 不改 `components/bsp`、`bsp_pins.h` 或 `partitions.csv`。
- 不破坏现有 L1241 私有 BLE 路径、HID 回退、绑定和原始诊断。
- LVGL 任务之外访问 LVGL 必须持有 `bsp_lvgl_lock()`。
- BLE 和按键回调只入队；不阻塞、不访问 LVGL。
- 扫雷要求手柄就绪，游戏期间保持 BLE 连接。
- 不创建逐格 LVGL 对象；使用单个棋盘对象 + 自绘回调。
- 中文显示文案必须被生成字体覆盖并通过 `tools/check_glyphs.py`。
- 不编辑 `docs/CHANGELOG*`。

---

## 文件结构

- `main/minesweeper.c/.h`：纯规则、光标、计时、输入边沿/连发。
- `main/minesweeper_store.c/.h`：NVS 最佳成绩。
- `main/minesweeper_view.c/.h`：难度、游戏、暂停/结算/断线视图。
- `main/app_menu_view.c/.h`：主菜单。
- `main/app_ui.c/.h`：新视图共用的 LVGL 辅助函数。
- `main/gamepad_ui.c/.h`：就绪判断和菜单动作。
- `main/gamepad_view.c/.h`：激活入口和菜单行。
- `main/gamepad_text.h`：新增中文文案宏。
- `main/main.c`：顶层模式和输入分发。
- `tests/test_minesweeper.c`：主机测试。
- `tools/validate.sh`：加入主机测试。
- `main/CMakeLists.txt`：加入新源文件。

---

### 任务 1：纯扫雷模块与主机测试

**文件：**
- 新建：`main/minesweeper.h`、`main/minesweeper.c`
- 新建：`tests/test_minesweeper.c`
- 修改：`tools/validate.sh`

**接口：**
- 产出 `ms_level_info_t`、`ms_game_t`、`ms_status_t`、`ms_action_t`。
- 产出 `ms_start`、`ms_restart`、`ms_toggle_pause`、`ms_move`、`ms_reveal`、`ms_flag`、`ms_chord`、`ms_elapsed_ms`、`ms_remaining`、`ms_input`。
- 难度：简单 9x9/10/24px、中等 12x12/25/18px、困难 16x16/40/13px。

- [ ] **步骤 1：创建公共头文件**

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

- [ ] **步骤 2：先写会失败的主机测试**

测试必须覆盖：首击安全、雷数、空白展开、插旗/剩余、胜负、暂停计时、光标钳制、按键边沿、方向连发、固定种子。

核心测试示例：

```c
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
}
```

- [ ] **步骤 3：运行测试，确认因缺少实现失败**

```bash
cc -std=c11 -Wall -Wextra -Werror -Imain tests/test_minesweeper.c main/minesweeper.c -o /tmp/test_minesweeper
```

预期：`main/minesweeper.c: No such file or directory`。

- [ ] **步骤 4：实现模块**

必须实现：

1. `ms_levels` 三档尺寸。
2. `ms_start` 清空数组、光标居中、状态进行中、计时归零、保存非零种子、`revision++`。
3. 首次翻开时布雷：排除点击格及八邻居；内部 xorshift；计算邻雷数。
4. `reveal_index`：忽略已翻开/已插旗；踩雷失败；数字 0 用迭代栈展开；胜利时停止计时并自动插旗。
5. `ms_flag` 只切换隐藏/插旗，更新 `flags`。
6. `ms_chord` 要求已翻开数字格且相邻旗数匹配。
7. `ms_elapsed_ms` 扣除暂停时间。
8. `ms_input` 用 `prev_buttons` 检测边沿，处理 A/B/X/Y、`+` 暂停、`-` 返回，方向连发 250ms/90ms。
9. `ms_move` 钳制光标。

- [ ] **步骤 5：运行测试并确认通过**

```bash
cc -std=c11 -Wall -Wextra -Werror -Imain tests/test_minesweeper.c main/minesweeper.c -o /tmp/test_minesweeper
/tmp/test_minesweeper
```

预期：`Minesweeper tests passed`。

- [ ] **步骤 6：加入静态门禁**

在 `tools/validate.sh` 中加入：

```bash
    "${CC:-cc}" -std=c11 -Wall -Wextra -Werror -Imain \
        tests/test_minesweeper.c main/minesweeper.c \
        -o "${test_dir}/test_minesweeper"
    "${test_dir}/test_minesweeper"
```

- [ ] **步骤 7：提交**

```bash
git add main/minesweeper.c main/minesweeper.h tests/test_minesweeper.c tools/validate.sh
git commit -m "feat(minesweeper): add pure game logic with host tests"
```

---

### 任务 2：手柄就绪判断与主菜单行

**文件：**
- 修改：`main/gamepad_ui.h`、`main/gamepad_ui.c`
- 修改：`tests/test_gamepad_ui.c`
- 修改：`main/gamepad_view.h`、`main/gamepad_view.c`
- 修改：`main/gamepad_text.h`

**接口：**
- 新增 `bool gamepad_ui_ready(const gamepad_ui_t *ui);`
- `ui_action_t` 增加 `bool menu;`
- 新增 `void gamepad_view_activate(void);`
- 设备列表变为 `n + 3` 行：刷新、筛选、返回主菜单。

- [ ] **步骤 1：加入就绪判断和菜单动作**

在 `gamepad_ui.h`：

```c
typedef struct { bool send; bool menu; gamepad_command_t command; gamepad_peer_t peer; } ui_action_t;
bool gamepad_ui_ready(const gamepad_ui_t *ui);
```

在 `gamepad_ui.c`：

```c
bool gamepad_ui_ready(const gamepad_ui_t *ui)
{
    return ui->link == GP_READY ||
           (ui->vendor && (ui->protocol_stage == IINE_WAITING ||
                           ui->protocol_stage == IINE_RECEIVING ||
                           ui->protocol_stage == IINE_NO_INPUT));
}
```

`gamepad_ui_key` 使用 `rows = n + 3`，第三个固定行返回菜单：

```c
} else if (ui->selected == n) { action.send = true; action.command = GP_CMD_REFRESH; }
else if (ui->selected == n + 1) { ui->show_all = !ui->show_all; ui->selected = 0; }
else { action.menu = true; }
```

- [ ] **步骤 2：视图增加菜单行**

`update_devices` 的 `rows` 改为 `n + 3`：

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

在 `gamepad_text.h` 增加 `TXT_LIST_MENU "返回主菜单"`。

- [ ] **步骤 3：激活入口**

`gamepad_view.h` 增加：

```c
void gamepad_view_activate(void);
```

`gamepad_view.c` 实现：

```c
void gamepad_view_activate(void)
{
    if (s_root) lv_screen_load(s_root);
}
```

- [ ] **步骤 4：更新主机测试**

调整行数断言，并加入：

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

- [ ] **步骤 5：运行测试与构建**

```bash
cc -std=c11 -Wall -Wextra -Werror -Imain tests/test_gamepad_ui.c main/gamepad_ui.c -o /tmp/test_gamepad_ui
/tmp/test_gamepad_ui
idf.py build
```

- [ ] **步骤 6：提交**

```bash
git add main/gamepad_ui.c main/gamepad_ui.h main/gamepad_view.c main/gamepad_view.h \
  main/gamepad_text.h tests/test_gamepad_ui.c
git commit -m "feat(minesweeper): add gamepad ready helper and menu row"
```

---

### 任务 3：NVS 最佳成绩

**文件：**
- 新建：`main/minesweeper_store.c/.h`
- 修改：`main/CMakeLists.txt`

**接口：**
- `void ms_store_load_all(uint32_t best[MS_LEVEL_COUNT]);`
- `esp_err_t ms_store_save(ms_level_t level, uint32_t seconds);`
- 命名空间 `iine_app`；键 `ms_easy`、`ms_medium`、`ms_hard`。

- [ ] **步骤 1：实现存储**

头文件：

```c
#pragma once
#include "esp_err.h"
#include "minesweeper.h"

void ms_store_load_all(uint32_t best[MS_LEVEL_COUNT]);
esp_err_t ms_store_save(ms_level_t level, uint32_t seconds);
```

实现使用 `nvs_open("iine_app", ...)`、`nvs_get_u32`、`nvs_set_u32`、`nvs_commit`。失败时返回错误或保留 0，绝不擦除命名空间。

- [ ] **步骤 2：加入源文件并构建**

```bash
idf.py build
```

- [ ] **步骤 3：提交**

```bash
git add main/minesweeper_store.c main/minesweeper_store.h main/CMakeLists.txt
git commit -m "feat(minesweeper): persist best times in NVS"
```

---

### 任务 4：中文文案与字体刷新

**文件：**
- 修改：`main/gamepad_text.h`
- 重新生成：`assets/fonts/gamepad_cjk_16.c`、`_20.c`、`_24.c`
- 修改：`assets/README.md`、`assets/README.zh_CN.md`

- [ ] **步骤 1：加入以下中文文案**

```c
#define TXT_LIST_MENU "返回主菜单"
#define TXT_MENU_GAMEPAD "手柄测试"
#define TXT_MENU_MINESWEEPER "扫雷"
#define TXT_MENU_CONNECTED "手柄已连接"
#define TXT_MENU_DISCONNECTED "手柄未连接"
#define TXT_MENU_FOOTER "上下选择 · 确定进入"
#define TXT_MS_TITLE "扫雷"
#define TXT_MS_DIFFICULTY_TITLE "选择难度"
#define TXT_MS_EASY "简单"
#define TXT_MS_MEDIUM "中等"
#define TXT_MS_HARD "困难"
#define TXT_MS_EASY_DETAIL "9×9 · 10 雷"
#define TXT_MS_MEDIUM_DETAIL "12×12 · 25 雷"
#define TXT_MS_HARD_DETAIL "16×16 · 40 雷"
#define TXT_MS_RESUME "继续当前局"
#define TXT_MS_RESUME_DETAIL "保留当前进度"
#define TXT_MS_BEST "最佳 %lu 秒"
#define TXT_MS_NO_BEST "最佳 --"
#define TXT_MS_FOOTER_DIFFICULTY "上下选择 · 确定开始"
#define TXT_MS_FOOTER_DIFFICULTY2 "长按确定返回主菜单"
#define TXT_MS_NEED_TITLE "请先连接手柄"
#define TXT_MS_NEED_HINT "短按确定去连接"
#define TXT_MS_NEED_FOOTER "长按确定返回主菜单"
#define TXT_MS_STATUS_PLAYING "进行中"
#define TXT_MS_STATUS_PAUSED "已暂停"
#define TXT_MS_STATUS_WON "胜利"
#define TXT_MS_STATUS_LOST "失败"
#define TXT_MS_TIME "时间 %lu 秒"
#define TXT_MS_REMAINING "剩余 %d 雷"
#define TXT_MS_PAUSED_TITLE "已暂停"
#define TXT_MS_PAUSED_HINT "按 + 或工牌确定继续"
#define TXT_MS_WON_TITLE "胜利"
#define TXT_MS_LOST_TITLE "失败"
#define TXT_MS_RESULT_TIME "用时 %lu 秒"
#define TXT_MS_NEW_RECORD "新纪录"
#define TXT_MS_RESULT_HINT "Y 重开 · - 难度 · 长按退出"
#define TXT_MS_DISCONNECTED_TITLE "手柄已断开"
#define TXT_MS_DISCONNECTED_HINT "短按确定去连接"
#define TXT_MS_DISCONNECTED_FOOTER "长按确定退出"
#define TXT_MS_FOOTER_GAME "A 翻开 · B 插旗 · X 周围 · Y 重开"
#define TXT_MS_FOOTER_GAME2 "+ 暂停 · - 难度 · 长按退出"
#define TXT_MS_GAME_TITLE "扫雷 · %s"
```

- [ ] **步骤 2：重新生成字体并检查覆盖**

```bash
python3 tools/generate_gamepad_fonts.py
python3 tools/check_glyphs.py
```

预期：`Glyph coverage: PASS`。

- [ ] **步骤 3：更新 assets README 说明**

在两个 README 中说明字体同时覆盖 `main/gamepad_text.h` 的扫雷文案，不新增字体文件。

- [ ] **步骤 4：构建并提交**

```bash
idf.py build
git add main/gamepad_text.h assets/fonts assets/README.md assets/README.zh_CN.md
git commit -m "feat(minesweeper): add Chinese copy and refresh fonts"
```

---

### 任务 5：共用辅助函数与主菜单

**文件：**
- 新建：`main/app_ui.c/.h`
- 新建：`main/app_menu_view.c/.h`
- 修改：`main/CMakeLists.txt`

**接口：**
- `app_ui_screen_create`、`app_ui_box`、`app_ui_text`、`app_ui_text_wrap`、`app_ui_set_text_color`、`app_ui_header`、`app_ui_footer`、`app_ui_battery`。
- `void app_menu_view_init(void);`
- `void app_menu_view_activate(void);`
- `void app_menu_view_update(int selected, int battery, bool gamepad_ready);`

- [ ] **步骤 1：实现 `app_ui`**

使用与 `gamepad_view.c` 相同的颜色常量，提供创建屏幕、盒子、标签、换行标签、页眉徽标、页脚和电池标签的辅助函数。

- [ ] **步骤 2：实现主菜单**

创建单个屏幕：标题、电池、两张 200x70 卡片、连接状态行、页脚。`app_menu_view_update` 高亮选中卡片并更新连接状态。

- [ ] **步骤 3：加入源文件、构建、提交**

```bash
idf.py build
git add main/app_ui.c main/app_ui.h main/app_menu_view.c main/app_menu_view.h main/CMakeLists.txt
git commit -m "feat(minesweeper): add shared UI helpers and main menu"
```

---

### 任务 6：扫雷视图

**文件：**
- 新建：`main/minesweeper_view.c/.h`
- 修改：`main/CMakeLists.txt`

**接口：**
- `typedef enum { MS_VIEW_CONNECT, MS_VIEW_DIFFICULTY, MS_VIEW_GAME } ms_view_page_t;`
- `void ms_view_init(void);`
- `void ms_view_activate(void);`
- `void ms_view_render(ms_view_page_t page, const ms_game_t *game, unsigned difficulty_selected, const uint32_t best[MS_LEVEL_COUNT], bool has_game, bool new_record, int battery, uint32_t now, bool connected);`

**布局：**

| 元素 | 位置 |
| --- | --- |
| 页眉 | 标题 x=16,y=10；徽标 x=150,y=10,52x24 |
| 状态行 | x=16,y=42，宽 208 |
| 棋盘 | 居中；简单 216x216、中等 216x216、困难 208x208；顶部 y=64 |
| 页脚线 | y=280；提示 y=284 与 y=302 |
| 难度行 | x=14,y=72+i*56,212x48 |
| 覆盖层 | 棋盘区域，半透明背景，居中标题/提示 |

- [ ] **步骤 1：实现自绘棋盘**

创建单个棋盘对象，添加 `LV_EVENT_DRAW_MAIN` 回调。回调从视图复制的 `ms_game_t` 快照读取状态，用 `lv_draw_rect` 画格子、`lv_draw_label` 画数字/旗标/地雷，用黄色描边画光标。只在 `revision` 或难度变化时 `lv_obj_invalidate(s_board)`。

- [ ] **步骤 2：实现页面**

创建屏幕、连接页（扫描列表/刷新/查看所有设备）、难度页（最多四行：继续 + 三档）、游戏页（页眉、状态行、棋盘、页脚、一个覆盖层）。`ms_view_render` 复制游戏快照、显示当前页、更新文字、按难度设置棋盘大小/位置、按状态显示暂停/胜负/断线覆盖层。

- [ ] **步骤 3：加入源文件、构建、提交**

```bash
idf.py build
git add main/minesweeper_view.c main/minesweeper_view.h main/CMakeLists.txt
git commit -m "feat(minesweeper): add LVGL board and game screens"
```

---

### 任务 7：顶层应用集成

**文件：**
- 修改：`main/main.c`
- 按需修改：`main/CMakeLists.txt`

**接口：**
- 模式：`APP_MODE_MENU`、`APP_MODE_GAMEPAD`、`APP_MODE_MINESWEEPER`。
- 主菜单 0=手柄，1=扫雷。
- 扫雷页状态：需要手柄、难度、游戏。
- 最佳成绩缓存、新纪录标志、结果保存标志。

- [ ] **步骤 1：加入模式与视图初始化**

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

启动时初始化三个视图，BLE 启动成功后加载最佳成绩，最后激活主菜单。

- [ ] **步骤 2：按模式分发按键**

- 主菜单：上/下选择；确定进入；长按无动作。
- 手柄：调用 `gamepad_ui_key`；`action.menu` 回主菜单；`action.send` 发送 BLE 命令。
- 扫雷连接页：上/下选择；确定连接或刷新；长按回主菜单；连接成功自动进入难度页。
- 难度页：上/下选择；确定继续或开始；长按回主菜单。
- 游戏页：短按确定暂停；长按回主菜单。

- [ ] **步骤 3：每 tick 分发手柄输入**

```c
bool ready = gamepad_ui_ready(&s_ui);
uint32_t buttons = ready && s_ui.decoded ? s_ui.input.buttons : 0;
uint8_t dir = ready ? gamepad_ui_dpad(&s_ui) : 0;
int dx = gamepad_ui_axis(&s_ui, 0, 100);
int dy = gamepad_ui_axis(&s_ui, 1, 100);
if (dx < -30) dir |= 8; else if (dx > 30) dir |= 4;
if (dy < -30) dir |= 1; else if (dy > 30) dir |= 2;
ms_action_t action = ms_input(&s_ms, buttons, dir, now);
if (action == MS_ACTION_BACK) { /* 暂停、回难度页、保留当前局 */ }
```

胜利时计算秒数；若没有最佳或更短，调用 `ms_store_save` 并设置 `s_ms_new_record`。

- [ ] **步骤 4：更新当前视图**

```c
if (s_mode == APP_MODE_MENU) app_menu_view_update(s_menu_selected, s_battery, gamepad_ui_ready(&s_ui));
else if (s_mode == APP_MODE_GAMEPAD) gamepad_view_update(&s_ui, s_battery, now);
else ms_view_render(s_ms_page, &s_ms, s_ms_selected, s_best, s_ms_has_game,
                    s_ms_new_record, s_battery, now, gamepad_ui_ready(&s_ui));
```

- [ ] **步骤 5：处理断线**

扫雷游戏中手柄未就绪时自动暂停，视图传 `connected=false`。短按确定进入扫雷连接页，长按确定回主菜单；游戏保留在内存。

- [ ] **步骤 6：构建与静态门禁**

```bash
idf.py build
./tools/validate.sh --static
```

- [ ] **步骤 7：提交**

```bash
git add main/main.c main/CMakeLists.txt
git commit -m "feat(minesweeper): integrate menu, modes, and controller input"
```

---

### 任务 8：完整门禁与真机验证

- [ ] **步骤 1：运行完整门禁**

```bash
./tools/validate.sh
```

预期：`Host tests: PASS`、`Firmware build: PASS`。

- [ ] **步骤 2：烧录并验证**

仅烧应用，按规格中的真机矩阵验证：

1. 主菜单和手柄状态。
2. 手柄“返回主菜单”行。
3. 未连接手柄时显示扫雷连接页；扫描、刷新、查看所有设备和连接正常。
4. 难度页与最佳成绩。
5. 简单局：首击安全、光标/连发、A/B/X/Y、计时、雷数。
6. 暂停/恢复、`-` 难度页继续行、长按回主菜单。
7. 胜负覆盖层、重开、最佳成绩重启后保留。
8. 游戏中断线暂停；重连后恢复。
9. 三档棋盘适配；困难模式可读；无缺字。
10. 连续数分钟无看门狗复位或明显内存耗尽。

- [ ] **步骤 3：报告**

```text
Build: PASS / FAIL / NOT RUN
Host tests: PASS / FAIL / NOT RUN
Device tests: PASS / FAIL / NOT RUN
Unverified: 剩余板卡、仪器或用户检查
```

---

## 自检

- 规格覆盖：主菜单、手柄菜单行、三档难度、首击安全、翻开/插旗/周围翻开、计时、暂停、继续、最佳成绩、断线处理、自绘棋盘、中文字体、主机测试、构建门禁、真机矩阵。
- 占位符扫描：每个任务给出精确文件、接口、命令、预期结果和提交信息；棋盘绘制和输入路径给出具体代码。
- 类型一致性：`ms_game_t`、`ms_level_t`、`ms_status_t`、`ms_action_t`、`ms_view_page_t`、`ui_action_t.menu`、`gamepad_ui_ready()` 在任务间一致使用。
