<p align="right">
  <a href="2026-12-02-power-management-design.zh_CN.md">简体中文</a> · <strong>English</strong>
</p>

# Whole-Device Low Power, Standby, and Screen-Off Design

- Date: 2026-12-02
- Status: approved design, implementation in progress
- Applies to the whole firmware: menu, gamepad, Minesweeper, and Jump Adventure

## 1. Summary

Add three power states to the whole device:

1. **Screen off** after 30 seconds without input: backlight off, app and BLE remain alive; any badge key or controller input wakes the screen.
2. **Standby** after 2 minutes: screen off, games paused, automatic light sleep with BLE modem sleep keeps the controller connected; only badge keys wake.
3. **Deep sleep** after 10 minutes: screen off, peripherals prepared, badge key wakes and reboots to the main menu.

Power management is always enabled: dynamic frequency scaling, FreeRTOS tickless idle, and Bluetooth modem sleep.

## 2. Decisions

| Topic | Decision |
| --- | --- |
| Low-power baseline | `esp_pm_configure` with 160/40 MHz DFS and light sleep enabled; BT modem sleep mode 1 with main XTAL. |
| Screen off | 30 s inactivity; backlight 0; app and BLE continue. |
| Standby | 2 min inactivity; screen off, game paused, automatic light sleep; BLE stays connected. |
| Deep sleep | 10 min inactivity; full sleep; badge key wakes; reboot to main menu. |
| Manual standby | Long OK on the main menu enters standby immediately. |
| Wake: screen off | Badge key or controller input; the waking event is swallowed. |
| Wake: standby | Badge key only; controller input does not wake and is ignored. |
| Wake: deep sleep | Badge key only (GPIO0 low); reboot. |
| Game behavior | Active Minesweeper/Jump game pauses on screen off/standby; user resumes after wake. |
| State across deep sleep | RAM state lost; bonds and best times remain in NVS; wake returns to the main menu. |
| Timer wake | Not used. |
| Controller wake from deep sleep | Not supported by hardware. |

## 3. State machine

`power_manager` is a pure host-tested state machine:

- `POWER_ACTIVE`
- `POWER_SCREEN_OFF`
- `POWER_STANDBY`

Transitions use the last activity time:

- Active -> screen off at 30 s.
- Screen off -> standby at 120 s.
- Standby -> deep sleep at 600 s.
- Any meaningful input -> active, resetting the timer.
- Manual standby -> standby immediately, resetting the timer.

`power_manager_update()` returns `NONE`, `SCREEN_OFF`, `STANDBY`, or `DEEP_SLEEP`; the app applies the transition.

## 4. Runtime behavior

- Screen off applies `bsp_display_backlight(0)`. Any game is paused.
- Standby applies the same screen-off behavior and stops game ticks. Automatic light sleep is handled by ESP-IDF PM/BT modem sleep, not a manual `esp_light_sleep_start`.
- Deep sleep:
  - reject if a badge key is held;
  - prepare the button/GPIO wake source, CW2017, shared I2C, and ST7789;
  - arm GPIO0 low-level wake;
  - call `esp_deep_sleep_start()`;
  - restart if preparation or deep sleep unexpectedly fails.
- Controller input while standing by is ignored and does not reset the inactivity timer.
- The waking event is swallowed until release to avoid accidental menu/game actions.
- App task tick slows to 200 ms while screen off and 500 ms while in standby.
- Deep sleep wake boots normally into the main menu.

## 5. Configuration

Tracked defaults:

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

## 6. UI copy

- Main menu footer second line: "Long OK to enter standby".
- No new pages; screen-off and standby have no UI because the screen is off.
- On wake, the existing page remains; a paused game shows its pause overlay.

## 7. Error handling

| Condition | Behavior |
| --- | --- |
| Key held before deep sleep | Skip sleep and retry later. |
| Button prepare fails | Restart the device. |
| GPIO wake arm fails | Restart the device. |
| Display/I2C/battery prepare fails | Log and continue where safe; restart if recovery is unsafe. |
| `esp_pm_configure` fails | Log warning; screen-off/standby/deep sleep still work. |
| Light sleep blocked by USB | Screen-off and pause still apply; deep sleep remains available. |
| Controller input in standby | Ignored; no wake. |

## 8. Testing

- Host test `tests/test_power_manager.c`: 30 s/120 s/600 s transitions, activity reset, manual standby, deep-sleep action.
- Static/firmware gates.
- Device:
  1. 30 s inactivity turns off backlight; badge key or controller input wakes; game is paused.
  2. 2 min enters standby; badge key wakes; controller input does not wake.
  3. 10 min enters deep sleep; badge key wakes to the main menu; bonds/best times survive.
  4. Main-menu long OK enters standby immediately.
  5. Screen-off/standby do not disconnect the controller in light sleep.
  6. Deep sleep preparation does not hang or reset unexpectedly.
  7. Games resume correctly after wake.
  8. Several minutes of screen-off/standby show no watchdog or BLE instability.

## 9. Out of scope

- Timer-based wake.
- Controller wake from deep sleep.
- Restoring the exact game/page after deep sleep.
- Changing BSP pins or the partition table.

## 10. Risks

- USB Serial/JTAG may limit light-sleep savings while a cable is attached.
- BT modem sleep behavior and wake latency need device measurement.
- Deep sleep preparation is terminal; failures restart the device.
- Screen-off alone does not power down the panel; it turns off the backlight.
