<p align="right">
  <strong>简体中文</strong> · <a href="2026-12-02-power-management-design.md">English</a>
</p>

# 整机低功耗、待机与屏幕关闭设计

- 日期：2026-12-02
- 状态：设计已确认，实现进行中
- 范围：整个固件（主菜单、手柄、扫雷、跳跃冒险）

## 1. 概述

为整机增加三个电源状态：

1. **屏幕关闭**：空闲 30 秒后背光关闭，应用和 BLE 继续运行；任意工牌按键或手柄输入可亮屏。
2. **待机**：空闲 2 分钟后进入；屏幕关闭、游戏暂停、自动浅睡，BLE modem sleep 保持手柄连接；仅工牌按键唤醒。
3. **深度睡眠**：空闲 10 分钟后进入；准备外设并深度睡眠；工牌按键唤醒后重启回主菜单。

整机始终启用动态调频、FreeRTOS tickless idle 和蓝牙 modem sleep。

## 2. 决策

| 主题 | 决策 |
| --- | --- |
| 低功耗基线 | `esp_pm_configure` 160/40 MHz DFS + light sleep；BT modem sleep mode 1 + main XTAL。 |
| 屏幕关闭 | 空闲 30 秒；背光 0；应用和 BLE 继续。 |
| 待机 | 空闲 2 分钟；屏幕关闭、游戏暂停、自动浅睡；BLE 保持连接。 |
| 深度睡眠 | 空闲 10 分钟；完全休眠；工牌按键唤醒；重启回主菜单。 |
| 手动待机 | 主菜单长按确定立即进入待机。 |
| 屏幕关闭唤醒 | 工牌按键或手柄输入；唤醒事件被吞掉。 |
| 待机唤醒 | 仅工牌按键；手柄输入不唤醒并被忽略。 |
| 深睡唤醒 | 仅工牌按键（GPIO0 低电平）；重启。 |
| 游戏行为 | 扫雷/跳跃冒险在关屏或待机时自动暂停；唤醒后继续。 |
| 深睡状态 | RAM 丢失；绑定和最佳成绩保留在 NVS；唤醒回主菜单。 |
| 定时唤醒 | 不使用。 |
| 深睡手柄唤醒 | 硬件不支持。 |

## 3. 状态机

`power_manager` 为纯主机可测状态机：

- `POWER_ACTIVE`
- `POWER_SCREEN_OFF`
- `POWER_STANDBY`

按最后活动时间转换：

- Active -> 30 秒后背光关闭。
- Screen off -> 120 秒后待机。
- Standby -> 600 秒后深睡。
- 任意有效输入 -> Active，重置计时。
- 手动待机 -> 立即待机，重置计时。

`power_manager_update()` 返回 `NONE`、`SCREEN_OFF`、`STANDBY` 或 `DEEP_SLEEP`，由应用执行。

## 4. 运行时行为

- 屏幕关闭调用 `bsp_display_backlight(0)`；正在进行的游戏暂停。
- 待机同样关屏，并停止游戏 tick；自动浅睡由 ESP-IDF PM/BT modem sleep 完成，不手动调用 `esp_light_sleep_start`。
- 深度睡眠：
  - 按键被按住时拒绝入睡并稍后重试；
  - 准备按键/GPIO 唤醒、CW2017、共享 I2C、ST7789；
  - 武装 GPIO0 低电平唤醒；
  - 调用 `esp_deep_sleep_start()`；
  - 准备失败或深睡意外返回时重启。
- 待机时忽略手柄输入，不重置空闲计时。
- 唤醒事件被吞掉直到松手，避免误触菜单或游戏。
- 应用任务在关屏时降为 200ms tick，待机时 500ms。
- 深睡唤醒后正常启动到主菜单。

## 5. 配置

跟踪的默认值：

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

## 6. 界面文案

- 主菜单页脚第二行：“长按确定进入待机”。
- 不新增页面；关屏和待机时屏幕已关闭。
- 唤醒后保留当前页面；暂停的游戏显示原有暂停覆盖层。

## 7. 异常处理

| 条件 | 行为 |
| --- | --- |
| 深睡前按键被按住 | 跳过本次入睡，稍后重试。 |
| 按键准备失败 | 重启设备。 |
| GPIO 唤醒武装失败 | 重启设备。 |
| 显示/I2C/电量准备失败 | 安全项记录后继续；无法恢复时重启。 |
| `esp_pm_configure` 失败 | 记录警告；关屏/待机/深睡仍可用。 |
| USB 阻止浅睡 | 仍执行关屏和暂停；深睡仍可用。 |
| 待机时手柄输入 | 忽略，不唤醒。 |

## 8. 测试

- 主机测试 `tests/test_power_manager.c`：30s/120s/600s 转换、活动重置、手动待机、深睡动作。
- 静态/固件门禁。
- 真机：
  1. 空闲 30 秒背光关闭；工牌按键或手柄输入亮屏；游戏暂停。
  2. 空闲 2 分钟进入待机；工牌按键唤醒；手柄输入不唤醒。
  3. 空闲 10 分钟进入深睡；工牌按键唤醒回主菜单；绑定/最佳成绩保留。
  4. 主菜单长按确定立即待机。
  5. 浅睡待机保持手柄连接。
  6. 深睡准备不挂起、不异常重启。
  7. 唤醒后游戏可继续。
  8. 关屏/待机数分钟无看门狗或 BLE 不稳定。

## 9. 不在本次范围

- 定时唤醒。
- 深睡手柄唤醒。
- 深睡后恢复精确游戏/页面。
- 修改 BSP 引脚或分区表。

## 10. 风险

- USB Serial/JTAG 连接时浅睡省电效果可能受限。
- BT modem sleep 行为和唤醒延迟需要真机测量。
- 深睡准备是终端操作；失败只能重启。
- 仅关屏不会关闭面板电源，只关闭背光。
