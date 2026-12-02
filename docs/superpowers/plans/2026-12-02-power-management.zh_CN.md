<p align="right">
  <strong>简体中文</strong> · <a href="2026-12-02-power-management.md">English</a>
</p>

# 整机电源管理实现计划

> **面向自动化执行者：** 必需子技能：使用 superpowers:subagent-driven-development（推荐）或 superpowers:executing-plans 逐任务执行本计划。步骤使用复选框（`- [ ]`）跟踪。

**目标：** 为整个固件加入屏幕关闭、待机、深度睡眠，并启用自动浅睡和蓝牙 modem sleep。

**架构：** 新增纯 `power_manager` 状态机，集成到应用任务，并启用 ESP-IDF 电源管理与 BT modem sleep。关屏只关闭背光；待机暂停游戏并通过自动浅睡保持 BLE；深睡准备外设并由工牌按键唤醒。

**技术栈：** ESP-IDF 5.5.3、ESP32-C3、NimBLE、FreeRTOS、esp_pm、NVS、主机 C 测试。

## 全局约束

- 不改 BSP 引脚、分区或手柄协议。
- LVGL 访问仍必须持有 `bsp_lvgl_lock()`。
- 深睡是终端操作；失败只能重启。
- 手柄输入不能唤醒深睡。
- 中文文案必须通过 `tools/check_glyphs.py`。
- 不编辑 `docs/CHANGELOG*`。

---

### 任务 1：电源状态机与主机测试

**文件：**
- 新建：`main/power_manager.c/.h`
- 新建：`tests/test_power_manager.c`
- 修改：`tools/validate.sh`、`main/CMakeLists.txt`

**接口：**
- `power_manager_init`、`power_manager_activity`、`power_manager_force_standby`、`power_manager_update`。
- 超时：30 秒关屏、120 秒待机、600 秒深睡。

- [ ] **步骤 1：写失败测试**，覆盖 30/120/600 秒转换、活动重置、手动待机。
- [ ] **步骤 2：实现状态机**，使用 `active_since` 与 `state`。
- [ ] **步骤 3：加入静态门禁并构建。**
- [ ] **步骤 4：提交** `feat(power): add low-power state machine`。

---

### 任务 2：应用集成

**文件：**
- 修改：`main/main.c`、`main/app_menu_view.c`、`main/gamepad_text.h`

- [ ] **步骤 1：在 `app_main` 配置 PM**：

```c
esp_pm_config_t pm_config = {
    .max_freq_mhz = 160,
    .min_freq_mhz = 40,
    .light_sleep_enable = true,
};
esp_pm_configure(&pm_config);
power_manager_init(&s_power, now_ms());
```

- [ ] **步骤 2：加入关屏/待机/深睡辅助函数**：
  - 暂停扫雷/跳跃冒险；
  - 背光 0/100；
  - 深睡顺序：按键、GPIO 唤醒、电量计、I2C、LVGL 锁、显示、`esp_deep_sleep_start`；
  - 不安全失败时重启。
- [ ] **步骤 3：每轮应用循环执行 `power_manager_update` 的动作。**
- [ ] **步骤 4：降频应用 tick**：关屏 200ms、待机 500ms；跳跃游戏 32ms，其余 50ms。
- [ ] **步骤 5：吞掉唤醒事件**：
  - 关屏：工牌按键或手柄输入唤醒，跳过唤醒事件；
  - 待机：仅工牌按键唤醒；忽略手柄输入，直到松手前跳过按键事件。
- [ ] **步骤 6：关屏/待机暂停游戏**，唤醒后保留暂停覆盖层。
- [ ] **步骤 7：主菜单长按确定手动待机**；增加页脚文案。
- [ ] **步骤 8：构建、静态门禁、提交** `feat(power): add standby and screen-off behavior`。

---

### 任务 3：电源配置

**文件：**
- 修改：`sdkconfig.defaults`

- [ ] **步骤 1：启用 PM、tickless idle 和 BT modem sleep**：

```text
CONFIG_PM_ENABLE=y
CONFIG_FREERTOS_USE_TICKLESS_IDLE=y
CONFIG_FREERTOS_IDLE_TIME_BEFORE_SLEEP=3
CONFIG_ESP_PHY_MAC_BB_PD=y
CONFIG_BT_CTRL_MODEM_SLEEP=y
CONFIG_BT_CTRL_MODEM_SLEEP_MODE_1=y
CONFIG_BT_CTRL_LPCLK_SEL_MAIN_XTAL=y
CONFIG_BT_CTRL_MAIN_XTAL_PU_DURING_LIGHT_SLEEP=y
```

- [ ] **步骤 2：重新生成 sdkconfig**（删除未跟踪的 `sdkconfig` 或重新配置），确认选项生效。
- [ ] **步骤 3：构建并提交** `feat(power): enable light sleep and BT modem sleep`。

---

### 任务 4：完整门禁与真机验证

- [ ] **步骤 1：运行 `./tools/validate.sh`**。
- [ ] **步骤 2：仅烧应用并验证**：
  1. 30 秒关屏；工牌/手柄唤醒；游戏暂停。
  2. 2 分钟待机；工牌唤醒；手柄输入不唤醒。
  3. 10 分钟深睡；工牌唤醒回主菜单；绑定/最佳成绩保留。
  4. 主菜单长按确定立即待机。
  5. 浅睡待机保持 BLE 连接。
  6. 唤醒后游戏可继续。
  7. 数分钟无看门狗/BLE 不稳定。
- [ ] **步骤 3：报告 Build / Host tests / Device tests / Unverified。**

---

## 自检

- 规格覆盖：PM 基线、关屏、待机、深睡、唤醒源、游戏暂停、手动待机、配置、测试、风险。
- 占位符扫描：每个任务有精确文件、接口、命令和提交信息。
- 类型一致性：`power_manager_t`、`power_action_t`、`power_manager_update()`、`s_power`、`s_screen_off`、`s_standby`。
