<p align="right">
  <a href="2026-12-02-power-management.zh_CN.md">简体中文</a> · <strong>English</strong>
</p>

# Whole-Device Power Management Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Add screen-off, standby, and deep-sleep behavior to the whole firmware, with automatic light sleep and Bluetooth modem sleep.

**Architecture:** Add a pure `power_manager` state machine, integrate it into the app task, and enable ESP-IDF power management plus BT modem sleep. Screen off only disables the backlight; standby pauses games and keeps BLE connected via automatic light sleep; deep sleep prepares peripherals and wakes on a badge key.

**Tech Stack:** ESP-IDF 5.5.3, ESP32-C3, NimBLE, FreeRTOS, esp_pm, NVS, host C tests.

## Global Constraints

- Do not change BSP pins, partitions, or the gamepad protocol.
- All LVGL access stays under `bsp_lvgl_lock()`.
- Deep sleep is terminal; failures restart the device.
- Controller input never wakes deep sleep.
- Chinese copy must pass `tools/check_glyphs.py`.
- Do not edit `docs/CHANGELOG*`.

---

### Task 1: Power state machine and host tests

**Files:**
- Create: `main/power_manager.c/.h`
- Create: `tests/test_power_manager.c`
- Modify: `tools/validate.sh`, `main/CMakeLists.txt`

**Interfaces:**
- `power_manager_init`, `power_manager_activity`, `power_manager_force_standby`, `power_manager_update`.
- Timeouts: 30 s screen off, 120 s standby, 600 s deep sleep.

- [ ] **Step 1: Write failing tests** for 30/120/600 s transitions, activity reset, and manual standby.
- [ ] **Step 2: Implement the state machine** using `active_since` and a `state` enum.
- [ ] **Step 3: Add the host test to the static gate** and build.
- [ ] **Step 4: Commit** with `feat(power): add low-power state machine`.

---

### Task 2: App integration

**Files:**
- Modify: `main/main.c`, `main/app_menu_view.c`, `main/gamepad_text.h`

- [ ] **Step 1: Configure PM** in `app_main`:

```c
esp_pm_config_t pm_config = {
    .max_freq_mhz = 160,
    .min_freq_mhz = 40,
    .light_sleep_enable = true,
};
esp_pm_configure(&pm_config);
power_manager_init(&s_power, now_ms());
```

- [ ] **Step 2: Add screen-off/standby/deep-sleep helpers**:
  - pause active Minesweeper/Jump game;
  - backlight 0/100;
  - deep sleep preparation order: button, GPIO wake, battery, I2C, LVGL lock, display, `esp_deep_sleep_start`;
  - restart on unsafe failures.
- [ ] **Step 3: Apply power actions** from `power_manager_update` every app loop.
- [ ] **Step 4: Slow the app tick** to 200 ms when screen off and 500 ms in standby; use 32 ms for Jump gameplay and 50 ms otherwise.
- [ ] **Step 5: Swallow wake events**:
  - screen off: any badge key or controller input wakes; skip the waking event;
  - standby: only badge key wakes; ignore controller input and skip events until release.
- [ ] **Step 6: Pause games** on screen off/standby and keep the pause overlay after wake.
- [ ] **Step 7: Manual standby** with long OK on the main menu; add the footer copy.
- [ ] **Step 8: Build, run static gate, commit** with `feat(power): add standby and screen-off behavior`.

---

### Task 3: Power management configuration

**Files:**
- Modify: `sdkconfig.defaults`

- [ ] **Step 1: Enable PM, tickless idle, and BT modem sleep**:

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

- [ ] **Step 2: Regenerate sdkconfig** (remove the untracked `sdkconfig` or reconfigure from defaults) and confirm the options are set.
- [ ] **Step 3: Build** and commit with `feat(power): enable light sleep and BT modem sleep`.

---

### Task 4: Full gate and device verification

- [ ] **Step 1: Run `./tools/validate.sh`**.
- [ ] **Step 2: Flash app-only and verify**:
  1. 30 s backlight off; badge/controller wakes; game paused.
  2. 2 min standby; badge wakes; controller input does not.
  3. 10 min deep sleep; badge wakes to the main menu; bonds/best times survive.
  4. Main-menu long OK enters standby.
  5. BLE stays connected during light sleep standby.
  6. Games resume after wake.
  7. No watchdog/BLE instability over several minutes.
- [ ] **Step 3: Report Build / Host tests / Device tests / Unverified.**

---

## Self-Review

- Spec coverage: PM baseline, screen off, standby, deep sleep, wake sources, game pause, manual standby, config, tests, risks.
- Placeholder scan: each task has exact files, interfaces, commands, and commit messages.
- Type consistency: `power_manager_t`, `power_action_t`, `power_manager_update()`, `s_power`, `s_screen_off`, `s_standby`.
