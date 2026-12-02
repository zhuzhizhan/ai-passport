<p align="right">
  <strong>简体中文</strong> · <a href="2026-12-02-jump-adventure.md">English</a>
</p>

# 《跳跃冒险》实现计划

> **面向自动化执行者：** 必需子技能：使用 superpowers:subagent-driven-development（推荐）或 superpowers:executing-plans 逐任务执行本计划。步骤使用复选框（`- [ ]`）跟踪。

**目标：** 在手柄固件中加入原创三关横版平台游戏，支持 BLE 手柄操作，包含金币、敌人、弹簧、移动平台、检查点、生命、终点和最佳用时。

**架构：** 新增纯定点物理平台模块、紧凑关卡描述并在开局展开到可变 tile 缓冲区、轻量 NVS 最佳成绩，以及包含连接页、关卡选择页和游戏页的跳跃视图。主菜单扩展到三项，并增加 `APP_MODE_JUMP` 输入分发。

**技术栈：** ESP-IDF 5.5.3、ESP32-C3、LVGL 9.5、NimBLE、NVS、FreeRTOS、主机 C 测试、Python 门禁。

## 全局约束

- 不使用任天堂角色、名称、关卡、音乐或美术；只用原创几何像素风。
- 不改 `components/bsp`、`bsp_pins.h` 或 `partitions.csv`。
- 不破坏手柄、扫雷、绑定或原始诊断。
- LVGL 任务之外访问 LVGL 必须持有 `bsp_lvgl_lock()`。
- BLE/按键回调只入队。
- 游戏区只用一个 LVGL 自绘对象，不创建逐格/逐实体对象。
- 物理固定 16ms；渲染约 30 FPS。
- 中文文案必须被字体覆盖并通过 `tools/check_glyphs.py`。
- 不编辑 `docs/CHANGELOG*`。

---

## 文件结构

- `main/jump_game.c/.h`：定点物理、碰撞、实体、关卡运行时。
- `main/jump_levels.c/.h`：三个原创关卡描述。
- `main/jump_store.c/.h`：NVS 最佳用时。
- `main/jump_view.c/.h`：连接、关卡选择、游戏、覆盖层。
- `main/app_menu_view.c/.h`：扩展为三项菜单。
- `main/main.c`：增加 `APP_MODE_JUMP` 与输入分发。
- `main/gamepad_text.h`：新增中文文案。
- `tests/test_jump_game.c`：主机测试。
- `tools/validate.sh`：加入主机测试。
- `main/CMakeLists.txt`：加入新源文件。

---

### 任务 1：纯平台运行时与主机测试

**文件：**
- 新建：`main/jump_game.h`、`main/jump_game.c`
- 新建：`tests/test_jump_game.c`
- 修改：`tools/validate.sh`

**接口：**
- 产出 `jg_tile_t`、`jg_level_t`、`jg_game_t`、`jg_rect_t`、`jg_point_t`、`jg_enemy_spawn_t`、`jg_mover_spawn_t`。
- 产出 `jg_start`、`jg_restart`、`jg_toggle_pause`、`jg_step`、`jg_elapsed_ms`、`jg_remaining_lives`。
- 常量：16px 格、80×15 关、玩家 10×14、步行 1.0、加速 1.6、跳跃 -4.5、重力 0.20、最大下落 6.0、弹簧 -6.0、敌人 0.5、平台 0.5。

- [ ] **步骤 1：创建公共头文件**，内容与英文计划 Task 1 的 `jump_game.h` 完全一致。
- [ ] **步骤 2：编写失败测试**，覆盖重力、跳跃、左右移动、碰撞、金币、敌人、弹簧、移动平台、检查点、终点、暂停和死亡。
- [ ] **步骤 3：运行测试确认失败**

```bash
cc -std=c11 -Wall -Wextra -Werror -Imain tests/test_jump_game.c main/jump_game.c -o /tmp/test_jump_game
```

预期：缺少 `jump_game.c`。

- [ ] **步骤 4：实现运行时**
  1. 16.16 定点数与速度/重力常量。
  2. `jg_start` 展开矩形/点列表、生成敌人/平台、设置检查点、重置生命/分数/计时。
  3. solid 判定包含地面、平台、弹簧。
  4. `move_x`/`move_y` 处理 tile 与移动平台碰撞；弹簧弹跳；落到平台设置 `on_mover`。
  5. 移动平台往返并携带站立玩家。
  6. 敌人巡逻、遇墙/悬空转向；踩踏/侧碰。
  7. 金币/检查点/终点/尖刺重叠。
  8. A 可变跳高；B 加速；Y 重开；`+` 暂停。
  9. 死亡、生命、复活、游戏结束；暂停扣除计时。
  10. 可见变化时 `revision++`。

- [ ] **步骤 5：运行测试并确认通过**

```bash
cc -std=c11 -Wall -Wextra -Werror -Imain tests/test_jump_game.c main/jump_game.c -o /tmp/test_jump_game
/tmp/test_jump_game
```

- [ ] **步骤 6：加入 `tools/validate.sh` 并提交**

```bash
git add main/jump_game.c main/jump_game.h tests/test_jump_game.c tools/validate.sh
git commit -m "feat(jump): add fixed-point platformer runtime with host tests"
```

---

### 任务 2：关卡描述

**文件：**
- 新建：`main/jump_levels.c/.h`
- 修改：`main/jump_game.c` 使用 `jg_levels`

- [ ] **步骤 1：编写三个 80×15 关卡**，用图块矩形 + 点列表描述地面、平台、弹簧、尖刺、金币、检查点、终点、敌人和移动平台。第一关简单，第二关增加平台和移动平台，第三关更紧凑、敌人更多。保证出生点、检查点、终点可达。
- [ ] **步骤 2：加入解析测试**，断言每关尺寸、出生点、终点/检查点存在，开局后出生点不在 solid 内。
- [ ] **步骤 3：构建并提交**

```bash
idf.py build
git add main/jump_levels.c main/jump_levels.h main/jump_game.c tests/test_jump_game.c
git commit -m "feat(jump): add three original level descriptors"
```

---

### 任务 3：NVS 最佳用时

**文件：**
- 新建：`main/jump_store.c/.h`
- 修改：`main/CMakeLists.txt`

**接口：**
- `void jg_store_load_all(uint32_t best[JG_LEVEL_COUNT]);`
- `esp_err_t jg_store_save(uint8_t level, uint32_t seconds);`
- 命名空间 `iine_app`，键 `jp_1`、`jp_2`、`jp_3`。

- [ ] **步骤 1：实现读写**，失败返回错误或保留 0，绝不擦除命名空间。
- [ ] **步骤 2：构建**。
- [ ] **步骤 3：提交** `feat(jump): persist best level times`。

---

### 任务 4：中文文案与字体

**文件：**
- 修改：`main/gamepad_text.h`
- 重新生成 `assets/fonts`
- 按需更新 assets README

- [ ] **步骤 1：加入以下文案**

```c
#define TXT_JUMP_MENU "跳跃冒险"
#define TXT_JUMP_TITLE "跳跃冒险"
#define TXT_JUMP_SELECT "选择关卡"
#define TXT_JUMP_LEVEL1 "第一关"
#define TXT_JUMP_LEVEL2 "第二关"
#define TXT_JUMP_LEVEL3 "第三关"
#define TXT_JUMP_RESUME "继续当前关卡"
#define TXT_JUMP_RESUME_DETAIL "保留当前进度"
#define TXT_JUMP_BEST "最佳 %lu 秒"
#define TXT_JUMP_NO_BEST "最佳 --"
#define TXT_JUMP_LEVEL_FOOTER "上下选择 · 确定开始"
#define TXT_JUMP_LEVEL_FOOTER2 "长按确定返回主菜单"
#define TXT_JUMP_COINS "金币 %u"
#define TXT_JUMP_LIVES "生命 %u"
#define TXT_JUMP_TIME "时间 %lu 秒"
#define TXT_JUMP_PAUSED "已暂停"
#define TXT_JUMP_PAUSED_HINT "按 + 或工牌确定继续"
#define TXT_JUMP_CLEAR "通关"
#define TXT_JUMP_GAME_OVER "游戏结束"
#define TXT_JUMP_RESULT_TIME "用时 %lu 秒"
#define TXT_JUMP_RESULT_COINS "金币 %u  得分 %u"
#define TXT_JUMP_NEW_RECORD "新纪录"
#define TXT_JUMP_RESULT_HINT "Y 重开 · - 关卡 · 长按退出"
#define TXT_JUMP_GAMEOVER_HINT "Y 重开 · - 关卡 · 长按退出"
#define TXT_JUMP_DISCONNECTED "手柄已断开"
#define TXT_JUMP_FOOTER_GAME "A 跳跃 · B 加速 · Y 重开"
#define TXT_JUMP_FOOTER_GAME2 "+ 暂停 · - 关卡 · 长按退出"
```

- [ ] **步骤 2：重新生成字体并检查**

```bash
python3 tools/generate_gamepad_fonts.py
python3 tools/check_glyphs.py
```

- [ ] **步骤 3：构建并提交** `feat(jump): add Chinese copy and refresh fonts`。

---

### 任务 5：跳跃视图

**文件：**
- 新建：`main/jump_view.c/.h`
- 修改：`main/CMakeLists.txt`

**接口：**
- `typedef enum { JUMP_VIEW_CONNECT, JUMP_VIEW_LEVELS, JUMP_VIEW_GAME } jump_view_page_t;`
- `void jump_view_init(void);`
- `void jump_view_activate(void);`
- `void jump_view_render(jump_view_page_t page, const jg_game_t *game, unsigned level_selected, const gamepad_ui_t *pad, unsigned connect_selected, const uint32_t best[JG_LEVEL_COUNT], bool has_run, bool new_record, int battery, uint32_t now, bool connected);`

**布局：**

| 元素 | 位置 |
| --- | --- |
| HUD | y=0..40；金币、生命、时间、电量 |
| 游戏区 | x=0,y=40,240x240 |
| 页脚线 | y=280；提示 284 与 302 |
| 关卡行 | x=14,y=72+i*56,212x48 |
| 覆盖层 | 20,92,200x120 |

- [ ] **步骤 1：实现自绘**：天空、15×15 可视图块、金币、弹簧、敌人、移动平台、检查点、终点、原创玩家。相机 x 跟随并钳制；每帧只失效一次。
- [ ] **步骤 2：实现连接页、关卡选择页、游戏页和暂停/通关/游戏结束/断线覆盖层**。连接页复用 `gamepad_ui_visible` 与 `gamepad_ui_display_name`。
- [ ] **步骤 3：构建并提交** `feat(jump): add platformer screens and custom draw`。

---

### 任务 6：主菜单与应用集成

**文件：**
- 修改：`main/app_menu_view.c/.h`、`main/main.c`、`main/CMakeLists.txt`

- [ ] **步骤 1：主菜单扩展为三项**，第三项“跳跃冒险”；调整卡片位置与选择循环。
- [ ] **步骤 2：加入 `APP_MODE_JUMP` 和状态**：
  - `jg_game_t s_jump`、`jump_view_page_t s_jump_page`、选择索引、连接索引、`s_jump_best[3]`、`has_run/new_record/result_saved/disconnected`。
  - 未就绪进入跳跃连接页；就绪进入关卡选择。
  - 连接成功自动进关卡选择；连接页支持刷新和查看所有设备。
  - 关卡页上/下、确定开始或继续、长按回主菜单。
  - 游戏中 A/B/Y/+ 来自手柄；工牌短按确定暂停；`-` 关卡；长按回主菜单。
  - 每帧读取手柄状态调用 `jg_step`；通关保存最佳用时。
  - 断线自动暂停并显示覆盖层；短按确定进入跳跃连接页。
- [ ] **步骤 3：跳跃游戏时应用任务使用 32ms tick**（每帧 2 个 16ms 物理步），其他模式保持 50ms。
- [ ] **步骤 4：构建、静态门禁、提交** `feat(jump): integrate Jump Adventure into the app`。

---

### 任务 7：完整门禁与真机验证

- [ ] **步骤 1：运行 `./tools/validate.sh`**。
- [ ] **步骤 2：仅烧应用并按规格真机矩阵验证**：
  1. 第三菜单项和连接页。
  2. 扫描/连接后自动进关卡选择。
  3. 三关与最佳用时。
  4. 移动、跳跃、加速、重开、暂停、关卡选择、退出。
  5. 金币、敌人、踩踏/侧碰、弹簧、移动平台、检查点、坑、终点。
  6. 通关结算与最佳用时重启保留。
  7. 断线暂停与重连。
  8. 布局可读性；连续数分钟。
- [ ] **步骤 3：报告 Build / Host tests / Device tests / Unverified。**

---

## 自检

- 规格覆盖：原创内容、三关、连接页、物理、金币、敌人、弹簧、移动平台、检查点、生命、终点、最佳用时、暂停、断线、HUD、测试、门禁、真机矩阵。
- 占位符扫描：每个任务给出精确文件、接口、命令、预期结果和提交信息；核心头文件、运行时规则和视图布局是具体的。
- 类型一致性：`jg_game_t`、`jg_level_t`、`jump_view_page_t`、`gamepad_ui_t`、`gamepad_ui_ready` 在任务间一致使用。


---

## 增强：马里奥式砖块与护盾

- 新增可顶碎砖块、道具块、已用块、实心管道。
- 从下方顶砖块会击碎并加 50 分。
- 顶道具块会变成已用块并释放护盾道具。
- 护盾抵挡一次敌人侧面伤害或尖刺伤害，并在 HUD 显示。
- 三个关卡加入新图块，并绘制道具实体。
- 扩展 `tests/test_jump_game.c`：砖块击碎、道具释放、护盾拾取、护盾抵挡。


## 增强：二段跳

- 离开地面后保留一次空中跳跃。
- 落地和成功踩踏后重置。
- 使用与地面跳跃相同的上冲速度。
- 扩展 `tests/test_jump_game.c`：地面跳 -> 空中跳 -> 不能三段跳 -> 落地重置。
