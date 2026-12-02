<p align="right">
  <strong>简体中文</strong> · <a href="2026-12-02-iine-gamepad-app.md">English</a>
</p>

# 良值 L1241 手柄应用实现计划

> **面向自动化执行者：** 必需子技能：使用 superpowers:subagent-driven-development（推荐）或 superpowers:executing-plans 逐任务执行本计划。步骤使用复选框（`- [ ]`）跟踪。

**目标：** 把基线硬件测试固件替换为手柄专用中文应用：连接良值 L1241 的实测私有 BLE 通道，保留通用 BLE HID 回退，提供实时输入可视化、原始数据诊断和绑定持久化。

**架构：** 移植参考仓库的纯协议/解码模块、BLE 主机模块和 UI 状态机；用全新的 LVGL 视图替换其直接 LCD 渲染器。BSP 保持不变。NimBLE host 在应用生命周期内常驻，由单一应用任务驱动 LVGL。

**技术栈：** ESP-IDF 5.5.3、ESP32-C3、NimBLE（central + observer + GATT client/server + 绑定）、LVGL 9.5、FreeRTOS、主机 C 测试、Python 门禁。

## 全局约束

- 目标 ESP32-C3，8 MB Flash，无 PSRAM，ESP-IDF 5.5.3。
- 不改 `components/bsp` 公共 API、`bsp_pins.h` 或 `partitions.csv`。
- 不实现 USB HID 桥接：ESP32-C3 只有 USB Serial/JTAG，没有 USB OTG。
- 不自动连接设备；每次连接都必须由用户按键发起。
- 保留 `demo_*.c`、`ui_pixel*.c`、`demo_navigation.c` 源文件，但从固件源列表移除。
- LVGL 任务之外访问任何 LVGL 对象必须持有 `bsp_lvgl_lock()`。
- BLE 回调和按键回调只入队有界消息；绝不阻塞，绝不访问 LVGL。
- NVS 初始化失败时绝不自动擦除。
- 不编辑 `docs/CHANGELOG.md` 或 `docs/CHANGELOG.zh_CN.md`。
- 中文 UI 文案以本文件为准；英文默认文档保持无 CJK，以通过 `tools/check_repo.py`。
- 每个中文显示字符串都必须被生成的 LVGL 字体覆盖，并通过 `tools/check_glyphs.py`。
- 参考源码固定到提交 `5838b54fdc49040a931f9fc5272318e0e497ea81`；其 MIT 许可保留在 `licenses/`。

---

## 文件结构

- `main/iine_protocol.c/.h`：纯 IINE 帧编解码与增量输入解码。
- `main/hid_input.c/.h`：纯标准 HID 描述符解析与解码。
- `main/gamepad_ui.c/.h`：纯应用状态机。
- `main/gamepad_hid.c/.h`：NimBLE central/HID 主机、扫描、连接、绑定、命令。
- `main/iine_link.c/.h`：IINE 私有握手与维持。
- `main/gamepad_text.h`：中文显示文案宏。
- `main/gamepad_view.c/.h`：LVGL 页面与控件更新。
- `main/main.c`：启动、BSP 初始化、应用队列/任务、BLE 启动。
- `assets/fonts/gamepad_cjk_16.c`、`_20.c`、`_24.c`：生成的 LVGL 字体。
- `tools/generate_gamepad_fonts.py`：可复现字体生成器。
- `licenses/LICENSE.esp32c3-iine-gamepad`、`licenses/OFL-NotoSansCJK.txt`：第三方许可。
- `tests/test_iine_protocol.c`、`tests/test_hid_input.c`、`tests/test_gamepad_ui.c`、`tests/fixtures/l1241_fw2702_input.txt`：主机测试。
- `tools/validate.sh`：加入新的主机测试命令。

---

### 任务 1：移植纯协议与 HID 解码并为它们加主机测试

**文件：**
- 新建：`main/iine_protocol.c`、`main/iine_protocol.h`
- 新建：`main/hid_input.c`、`main/hid_input.h`
- 新建：`tests/test_iine_protocol.c`、`tests/test_hid_input.c`
- 新建：`tests/fixtures/l1241_fw2702_input.txt`
- 修改：`tools/validate.sh`

**接口：**
- 产出：`iine_packet_build()`、`iine_packet_parse()`、`iine_request_allowed()`、`iine_input_decode()`、`hid_input_parse()`、`hid_input_decode()`，签名与参考头文件一致。
- 产出：`iine_packet_t`，包含 `opcode`、`serial`、`length`、`payload[15]`。
- 产出：`hid_input_state_t`，包含 `buttons`、`axes[6]`、`axes_present`、`hat`、`dpad`。

- [ ] **步骤 1：先写会失败的测试**

```bash
mkdir -p tests/fixtures
curl -fsSL https://raw.githubusercontent.com/1ikeMcFlurry/esp32c3-iine-gamepad/5838b54fdc49040a931f9fc5272318e0e497ea81/tests/test_iine_protocol.c -o tests/test_iine_protocol.c
curl -fsSL https://raw.githubusercontent.com/1ikeMcFlurry/esp32c3-iine-gamepad/5838b54fdc49040a931f9fc5272318e0e497ea81/tests/test_hid_input.c -o tests/test_hid_input.c
curl -fsSL https://raw.githubusercontent.com/1ikeMcFlurry/esp32c3-iine-gamepad/5838b54fdc49040a931f9fc5272318e0e497ea81/tests/fixtures/l1241_fw2702_input.txt -o tests/fixtures/l1241_fw2702_input.txt
```

- [ ] **步骤 2：把测试加入静态门禁**

在 `tools/validate.sh` 的 `run_static_checks()` 中、Python 测试块之前加入：

```bash
    "${CC:-cc}" -std=c11 -Wall -Wextra -Werror -Imain \
        tests/test_iine_protocol.c main/iine_protocol.c \
        -o "${test_dir}/test_iine_protocol"
    "${test_dir}/test_iine_protocol" tests/fixtures/l1241_fw2702_input.txt
    "${CC:-cc}" -std=c11 -Wall -Wextra -Werror -Imain \
        tests/test_hid_input.c main/hid_input.c \
        -o "${test_dir}/test_hid_input"
    "${test_dir}/test_hid_input"
```

- [ ] **步骤 3：运行测试，确认因缺少头文件而失败**

运行：

```bash
cc -std=c11 -Wall -Wextra -Werror -Imain tests/test_iine_protocol.c main/iine_protocol.c -o /tmp/test_iine_protocol
```

预期：失败，报 `main/iine_protocol.c: No such file or directory`。

- [ ] **步骤 4：引入固定版本的纯实现**

```bash
curl -fsSL https://raw.githubusercontent.com/1ikeMcFlurry/esp32c3-iine-gamepad/5838b54fdc49040a931f9fc5272318e0e497ea81/main/iine_protocol.c -o main/iine_protocol.c
curl -fsSL https://raw.githubusercontent.com/1ikeMcFlurry/esp32c3-iine-gamepad/5838b54fdc49040a931f9fc5272318e0e497ea81/main/iine_protocol.h -o main/iine_protocol.h
curl -fsSL https://raw.githubusercontent.com/1ikeMcFlurry/esp32c3-iine-gamepad/5838b54fdc49040a931f9fc5272318e0e497ea81/main/hid_input.c -o main/hid_input.c
curl -fsSL https://raw.githubusercontent.com/1ikeMcFlurry/esp32c3-iine-gamepad/5838b54fdc49040a931f9fc5272318e0e497ea81/main/hid_input.h -o main/hid_input.h
```

在每个移植的 `.c`/`.h` 文件顶部加入归属说明：

```c
/* Ported from 1ikeMcFlurry/esp32c3-iine-gamepad (MIT); see licenses/LICENSE.esp32c3-iine-gamepad. */
```

- [ ] **步骤 5：运行两个测试并确认通过**

运行：

```bash
cc -std=c11 -Wall -Wextra -Werror -Imain tests/test_iine_protocol.c main/iine_protocol.c -o /tmp/test_iine_protocol
/tmp/test_iine_protocol tests/fixtures/l1241_fw2702_input.txt
cc -std=c11 -Wall -Wextra -Werror -Imain tests/test_hid_input.c main/hid_input.c -o /tmp/test_hid_input
/tmp/test_hid_input
```

预期输出包含：

```text
IINE codec: captured exchange, corruption/truncation, bounds, request allowlist passed
L1241 replay: 358 captured packets, 12 buttons/release, dpad, 6 axes [0,255] passed
PASS: HID reports, bit fields, signed axes, report IDs, collections, malformed maps, 20000 random maps
```

- [ ] **步骤 6：提交**

```bash
git add main/iine_protocol.c main/iine_protocol.h main/hid_input.c main/hid_input.h \
  tests/test_iine_protocol.c tests/test_hid_input.c tests/fixtures/l1241_fw2702_input.txt tools/validate.sh
git commit -m "feat(gamepad): port IINE codec and HID decoder with host tests"
```

---

### 任务 2：移植纯手柄 UI 状态机

**文件：**
- 新建：`main/gamepad_ui.c`、`main/gamepad_ui.h`
- 新建：`tests/test_gamepad_ui.c`
- 修改：`tools/validate.sh`

**接口：**
- 使用：`gamepad_hid.h` 与 `hid_input.h` 中的类型（`gamepad_event_t`、`gamepad_peer_t`、`hid_input_state_t`）。
- 产出：`gamepad_ui_init()`、`gamepad_ui_event()`、`gamepad_ui_key()`、`gamepad_ui_visible()`、`gamepad_ui_axis()`、`gamepad_ui_dpad()`。
- 产出：`void gamepad_ui_display_name(const char *src, char *dst, size_t size);`，用于运行期 ASCII 过滤约定。
- 移除：本项目的 `gamepad_ui_render()`；由 LVGL 视图替代。

- [ ] **步骤 1：引入参考测试，并删除其渲染器测试**

```bash
curl -fsSL https://raw.githubusercontent.com/1ikeMcFlurry/esp32c3-iine-gamepad/5838b54fdc49040a931f9fc5272318e0e497ea81/tests/test_gamepad_ui.c -o tests/test_gamepad_ui.c
```

在 `tests/test_gamepad_ui.c` 中：

1. 删除整个 `test_render(void)` 函数。它引用已移除的直接渲染 API，不属于 LVGL 设计。
2. 从 `main()` 中删除 `test_render();`。
3. 在 `main()` 前加入：

```c
static void test_display_name(void)
{
    char out[16];
    gamepad_ui_display_name("Invalid \xF0\x9F", out, sizeof(out));
    assert(!strcmp(out, "Invalid ??"));
    gamepad_ui_display_name(NULL, out, sizeof(out));
    assert(!out[0]);
}
```

4. 在 `main()` 中调用 `test_display_name();`。

- [ ] **步骤 2：把 UI 测试加入 `tools/validate.sh`**

在 `run_static_checks()` 中加入：

```bash
    "${CC:-cc}" -std=c11 -Wall -Wextra -Werror -Imain \
        tests/test_gamepad_ui.c main/gamepad_ui.c \
        -o "${test_dir}/test_gamepad_ui"
    "${test_dir}/test_gamepad_ui"
```

- [ ] **步骤 3：运行测试，确认因缺少头文件而失败**

运行：

```bash
cc -std=c11 -Wall -Wextra -Werror -Imain tests/test_gamepad_ui.c main/gamepad_ui.c -o /tmp/test_gamepad_ui
```

预期：失败，报 `main/gamepad_ui.c: No such file or directory`。

- [ ] **步骤 4：引入 UI 状态机并适配**

```bash
curl -fsSL https://raw.githubusercontent.com/1ikeMcFlurry/esp32c3-iine-gamepad/5838b54fdc49040a931f9fc5272318e0e497ea81/main/gamepad_ui.c -o main/gamepad_ui.c
curl -fsSL https://raw.githubusercontent.com/1ikeMcFlurry/esp32c3-iine-gamepad/5838b54fdc49040a931f9fc5272318e0e497ea81/main/gamepad_ui.h -o main/gamepad_ui.h
```

执行以下精确修改：

1. 在 `main/gamepad_ui.h` 中删除：

```c
void gamepad_ui_render(const gamepad_ui_t *ui, uint32_t now, uint16_t *pixels, int y, int height);
```

2. 在 `main/gamepad_ui.h` 的 `gamepad_ui_dpad` 后加入：

```c
/* Copy a BLE name into a display-safe ASCII string; unsupported bytes become '?'. */
void gamepad_ui_display_name(const char *src, char *dst, size_t size);
```

3. 在 `main/gamepad_ui.c` 末尾加入：

```c
void gamepad_ui_display_name(const char *src, char *dst, size_t size)
{
    if (!dst || !size) return;
    size_t out = 0;
    if (src) {
        for (const unsigned char *p = (const unsigned char *)src; *p && out + 1 < size; ++p)
            dst[out++] = (*p >= 0x20 && *p < 0x7f) ? (char)*p : '?';
    }
    dst[out] = 0;
}
```

4. 在两个文件中加入归属说明。

- [ ] **步骤 5：运行 UI 测试并确认通过**

运行：

```bash
cc -std=c11 -Wall -Wextra -Werror -Imain tests/test_gamepad_ui.c main/gamepad_ui.c -o /tmp/test_gamepad_ui
/tmp/test_gamepad_ui
```

预期：

```text
UI tests passed: selection, forget/cancel, capacity, axes, hat, disconnect, stripe bounds
```

- [ ] **步骤 6：提交**

```bash
git add main/gamepad_ui.c main/gamepad_ui.h tests/test_gamepad_ui.c tools/validate.sh
git commit -m "feat(gamepad): port pure UI state machine and ASCII name filter"
```

---

### 任务 3：移植 BLE 主机与 IINE 私有链路

**文件：**
- 新建：`main/gamepad_hid.c`、`main/gamepad_hid.h`
- 新建：`main/iine_link.c`、`main/iine_link.h`
- 修改：`main/CMakeLists.txt`（先加入新源文件，暂时保留旧源文件）
- 修改：`sdkconfig.defaults`

**接口：**
- 使用：`hid_input_*`、`iine_*`、`gamepad_event_t`、`gamepad_peer_t`。
- 产出：`esp_err_t gamepad_hid_start(gamepad_event_cb_t callback);`
- 产出：`bool gamepad_hid_command(gamepad_command_t command, const gamepad_peer_t *peer);`
- 产出：`void iine_link_init(...)`、`void iine_link_start(...)`、`bool iine_link_notification(...)`、`bool iine_link_disconnect(void)`、`void iine_link_reset(void)`。

- [ ] **步骤 1：引入 BLE 模块**

```bash
curl -fsSL https://raw.githubusercontent.com/1ikeMcFlurry/esp32c3-iine-gamepad/5838b54fdc49040a931f9fc5272318e0e497ea81/main/gamepad_hid.c -o main/gamepad_hid.c
curl -fsSL https://raw.githubusercontent.com/1ikeMcFlurry/esp32c3-iine-gamepad/5838b54fdc49040a931f9fc5272318e0e497ea81/main/gamepad_hid.h -o main/gamepad_hid.h
curl -fsSL https://raw.githubusercontent.com/1ikeMcFlurry/esp32c3-iine-gamepad/5838b54fdc49040a931f9fc5272318e0e497ea81/main/iine_link.c -o main/iine_link.c
curl -fsSL https://raw.githubusercontent.com/1ikeMcFlurry/esp32c3-iine-gamepad/5838b54fdc49040a931f9fc5272318e0e497ea81/main/iine_link.h -o main/iine_link.h
```

- [ ] **步骤 2：适配公共头文件**

在 `main/gamepad_hid.h` 中加入 `#include "esp_err.h"`，并把启动声明改为：

```c
esp_err_t gamepad_hid_start(gamepad_event_cb_t callback);
```

删除头文件中可能存在的 Kconfig 专用宏。保留 `GAMEPAD_MAX_PEERS`、事件枚举、peer 类型和命令枚举不变。

- [ ] **步骤 3：把 `gamepad_hid.c` 适配到本项目**

在文件顶部附近加入：

```c
#define GAMEPAD_NVS_NAMESPACE "iine_app"
```

把所有 `nvs_open("iine_demo", ...)` 替换为 `nvs_open(GAMEPAD_NVS_NAMESPACE, ...)`。

把整个 `name_matches()` 替换为：

```c
static bool name_matches(const char *name)
{
    char lower[40];
    size_t i = 0;
    for (; name[i] && i < sizeof(lower) - 1; ++i) lower[i] = tolower((unsigned char)name[i]);
    lower[i] = 0;
    return strstr(lower, "gamepad") || strstr(lower, "controller") || strstr(lower, "iine");
}
```

删除 `CONFIG_IINE_PEER_ADDRESS` 代码块、`s_filter_address`/`s_have_address` 变量，以及 `scan_result()` 中的地址过滤检查。本应用没有地址过滤。

把 `gamepad_hid_start()` 替换为返回错误的版本（保留现有 NVS 读取、安全配置、callout 和 `iine_link_init` 细节）：

```c
esp_err_t gamepad_hid_start(gamepad_event_cb_t callback)
{
    s_callback = callback;
    s_commands = xQueueCreate(8, sizeof(command_t));
    if (!s_commands) return ESP_ERR_NO_MEM;

    esp_err_t err = nvs_flash_init();
    if (err != ESP_OK) {
        status("NVS init failed 0x%x. Existing data preserved; no automatic erase.", err);
        link_state(GP_ERROR, "NVS initialization failed");
        return err;
    }

    nvs_handle_t saved_handle;
    if (nvs_open(GAMEPAD_NVS_NAMESPACE, NVS_READONLY, &saved_handle) == ESP_OK) {
        size_t size = sizeof(s_saved);
        if (nvs_get_blob(saved_handle, "last_peer", &s_saved, &size) == ESP_OK &&
            size == sizeof(s_saved) && s_saved.address_type <= 3 && s_saved.name[0]) {
            s_saved.name[sizeof(s_saved.name) - 1] = 0;
            s_saved.saved = true;
            s_saved.seen = false;
            s_have_saved = true;
        }
        nvs_close(saved_handle);
    }

    err = nimble_port_init();
    if (err != ESP_OK) {
        status("nimble_port_init failed 0x%x", err);
        link_state(GP_ERROR, "Bluetooth initialization failed");
        return err;
    }
    ble_svc_gap_init();
    ble_svc_gatt_init();
    if (ble_svc_gap_device_name_set("Folo Gamepad") != 0) {
        link_state(GP_ERROR, "Bluetooth name setup failed");
        return ESP_FAIL;
    }
    ble_hs_cfg.sync_cb = on_sync;
    ble_hs_cfg.reset_cb = on_reset;
    ble_hs_cfg.sm_io_cap = BLE_SM_IO_CAP_NO_IO;
    ble_hs_cfg.sm_bonding = 1;
    ble_hs_cfg.sm_mitm = 0;
    ble_hs_cfg.sm_sc = 1;
    ble_hs_cfg.sm_our_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
    ble_hs_cfg.sm_their_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
    ble_hs_cfg.store_status_cb = ble_store_util_status_rr;
    ble_store_config_init();
    ble_npl_callout_init(&s_retry, nimble_port_get_dflt_eventq(), scan_start, NULL);
    ble_npl_callout_init(&s_timeout, nimble_port_get_dflt_eventq(), setup_timeout, NULL);
    ble_npl_callout_init(&s_command_poll, nimble_port_get_dflt_eventq(), command_poll, NULL);
    iine_link_init(vendor_event, fail);
    ble_npl_callout_reset(&s_command_poll, ble_npl_time_ms_to_ticks32(50));
    status("Folo Gamepad: IINE private channel + generic BLE HID");
    nimble_port_freertos_init(host_task);
    return ESP_OK;
}
```

在四个移植文件中加入归属说明。

- [ ] **步骤 4：更新 `sdkconfig.defaults` 中的 BLE 配置**

把现有 Bluetooth 配置块替换为：

```text
# --- Bluetooth LE / NimBLE ---
CONFIG_BT_ENABLED=y
CONFIG_BT_NIMBLE_ENABLED=y
CONFIG_BT_NIMBLE_ROLE_CENTRAL=y
CONFIG_BT_NIMBLE_ROLE_OBSERVER=y
CONFIG_BT_NIMBLE_ROLE_PERIPHERAL=y
CONFIG_BT_NIMBLE_ROLE_BROADCASTER=n
CONFIG_BT_NIMBLE_GATT_CLIENT=y
CONFIG_BT_NIMBLE_GATT_SERVER=y
CONFIG_BT_NIMBLE_MAX_CONNECTIONS=1
CONFIG_BT_NIMBLE_MAX_BONDS=2
CONFIG_BT_NIMBLE_MAX_CCCDS=16
CONFIG_BT_NIMBLE_ATT_PREFERRED_MTU=256
CONFIG_BT_NIMBLE_NVS_PERSIST=y
CONFIG_BT_NIMBLE_SM_LEGACY=y
CONFIG_BT_NIMBLE_SM_SC=y
CONFIG_BT_NIMBLE_HOST_TASK_STACK_SIZE=6144
CONFIG_BT_NIMBLE_HOST_BASED_PRIVACY=n
CONFIG_BT_CTRL_BLE_MAX_ACT=2
```

- [ ] **步骤 5：把源文件加入 `main/CMakeLists.txt`**

在现有 `SRCS` 列表中加入 `"gamepad_hid.c" "iine_link.c"`。本任务暂时保留旧 demo 源文件。

- [ ] **步骤 6：构建固件，证明模块可编译**

运行：

```bash
idf.py set-target esp32c3
idf.py build
```

预期：`Project build complete.`。如果缺少 `ble_store_config_init` 符号，确认 `CONFIG_BT_NIMBLE_NVS_PERSIST=y` 后清理并重新配置。

- [ ] **步骤 7：提交**

```bash
git add main/gamepad_hid.c main/gamepad_hid.h main/iine_link.c main/iine_link.h \
  main/CMakeLists.txt sdkconfig.defaults
git commit -m "feat(gamepad): port NimBLE host and IINE private link"
```

---

### 任务 4：加入中文文案、生成 LVGL 字体并记录许可

**文件：**
- 新建：`main/gamepad_text.h`
- 新建：`tools/generate_gamepad_fonts.py`
- 新建：`assets/fonts/gamepad_cjk_16.c`、`_20.c`、`_24.c`
- 新建：`licenses/LICENSE.esp32c3-iine-gamepad`、`licenses/OFL-NotoSansCJK.txt`
- 修改：`main/CMakeLists.txt`
- 修改：`assets/README.md`、`assets/README.zh_CN.md`

**接口：**
- 产出字体符号 `gamepad_cjk_16`、`gamepad_cjk_20`、`gamepad_cjk_24`。
- 产出 `TXT_*` 宏，供 `gamepad_view.c` 和 `main.c` 使用。

- [ ] **步骤 1：创建 `main/gamepad_text.h`**

```c
#pragma once

#define TXT_APP_TITLE "良值手柄"
#define TXT_CONNECT_TITLE "连接手柄"
#define TXT_LIVE_TITLE "手柄测试"
#define TXT_RAW_TITLE "原始数据"
#define TXT_FORGET_TITLE "取消配对"
#define TXT_BADGE_SCANNING "搜索中"
#define TXT_BADGE_RETRY "重试"
#define TXT_BADGE_UNSUPPORTED "不支持"
#define TXT_BADGE_PAIRING "配对中"
#define TXT_BADGE_CONNECTED "已连接"
#define TXT_BADGE_LIVE "实时"
#define TXT_BADGE_CONFIRM "确认"
#define TXT_BADGE_RECEIVING "有数据"
#define TXT_BADGE_ADAPTING "待适配"
#define TXT_BADGE_ERROR "错误"
#define TXT_LIST_HINT "手柄：长按 配对键 + A 约 3 秒"
#define TXT_LIST_HINT2 "选择 IINE GAMEPAD 进行适配"
#define TXT_LIST_EMPTY "等待手柄出现"
#define TXT_LIST_EMPTY2 "也可切换查看所有蓝牙设备"
#define TXT_LIST_REFRESH "刷新设备列表"
#define TXT_LIST_SHOW_ALL "查看所有蓝牙设备"
#define TXT_LIST_ONLY_GAMEPAD "只看手柄设备"
#define TXT_LIST_SAVED "已配对"
#define TXT_LIST_SELECTABLE "可选择"
#define TXT_LIST_SAVED_DETAIL "已保存 / 唤醒后重连"
#define TXT_LIST_LOST_DETAIL "未再发现 / 可重试"
#define TXT_FOOTER_LIST "上下选择 · 确定连接"
#define TXT_FOOTER_UNPAIR "已配对设备：长按确定可取消配对"
#define TXT_FOOTER_CONNECT "请保持手柄在配对模式"
#define TXT_FOOTER_CANCEL "长按确定：取消并返回"
#define TXT_FOOTER_LIVE "短按数据页 · 长按断开返回"
#define TXT_FOOTER_RAW "短按图形页 · 长按断开返回"
#define TXT_FOOTER_PRESS "蓝色为按住 · 浅蓝为刚按过"
#define TXT_FOOTER_RAW_HINT "当前显示原始输入字节"
#define TXT_STEP_CONNECT "连接蓝牙设备"
#define TXT_STEP_SECURE "配对并建立加密"
#define TXT_STEP_DISCOVER "读取手柄输入服务"
#define TXT_STEP_LIVE "进入实时操作界面"
#define TXT_STICK_LEFT "左"
#define TXT_STICK_RIGHT "右"
#define TXT_AXIS_FORMAT "%s %ld / %ld"
#define TXT_DPAD_UP "上"
#define TXT_DPAD_DOWN "下"
#define TXT_DPAD_RIGHT "右"
#define TXT_DPAD_LEFT "左"
#define TXT_DPAD_LABEL "方向键"
#define TXT_BUTTON_LABEL "按键"
#define TXT_BUTTON_HINT "按下即高亮"
#define TXT_LIVE_COUNT "输入 #%lu  %s"
#define TXT_RAW_RECEIVED "接收 %lu  校验失败 %lu"
#define TXT_RAW_REPORT "Report %u / %u bytes"
#define TXT_RAW_CHANGED "数据变化 %lu  /  %u bytes"
#define TXT_LIVE_WAIT "等待操作"
#define TXT_LIVE_DECODED "实时显示"
#define TXT_LIVE_RAW "原始数据"
#define TXT_RAW_UNKNOWN_TITLE "已收到未识别的输入"
#define TXT_RAW_UNKNOWN_HINT "请切换手柄模式后重新连接"
#define TXT_STAGE_IDENTIFY "正在识别私有协议"
#define TXT_STAGE_KEEP "请保持手柄开启"
#define TXT_STAGE_CAPS "协议已识别，查询能力"
#define TXT_STAGE_STARTING "正在开启按键测试"
#define TXT_STAGE_WAITING "等待手柄操作数据"
#define TXT_STAGE_MOVE "请按键、移动摇杆观察变化"
#define TXT_STAGE_RECEIVING "已收到实时数据"
#define TXT_STAGE_CHANGED "字节变化会亮起，映射待确认"
#define TXT_STAGE_NO_INPUT "已连接，尚无输入数据"
#define TXT_STAGE_NO_INPUT_HINT "按键后仍无变化则需继续适配"
#define TXT_STAGE_UNKNOWN "私有协议暂未识别"
#define TXT_STAGE_UNKNOWN_HINT "尚未开启测试，可返回重试"
#define TXT_FORGET_QUESTION "移除这台设备的配对记录？"
#define TXT_FORGET_HINT "下次连接需要重新配对。"
#define TXT_FORGET_ACTION "短按确定：移除配对"
#define TXT_FORGET_CANCEL "长按确定：保留配对并返回"
#define TXT_ERR_BLE "蓝牙初始化失败，请重启"
#define TXT_ERR_DISPLAY "显示/LVGL 初始化失败，请重启"
#define TXT_ERR_BUTTON "按键初始化失败，请重启"
#define TXT_ERR_MEMORY "内存不足，请重启"
#define TXT_ERR_CONNECT "连接失败，请重试"
#define TXT_ERR_PASSKEY "需要密码，请切换配对 + A 模式"
```

- [ ] **步骤 2：创建 `tools/generate_gamepad_fonts.py`**

```python
#!/usr/bin/env python3
"""Generate LVGL CJK fonts for the gamepad UI.

The generated sources are committed, so firmware builds do not need Node,
network access, or the source OTF. Regenerate after changing UI text.
"""
import hashlib
import subprocess
import sys
from pathlib import Path
from urllib.request import urlopen

ROOT = Path(__file__).resolve().parent.parent
FONT_REVISION = "f8d157532fbfaeda587e826d4cd5b21a49186f7c"
FONT_URL = (
    "https://raw.githubusercontent.com/notofonts/noto-cjk/" + FONT_REVISION
    + "/Sans/OTF/SimplifiedChinese/NotoSansCJKsc-Regular.otf"
)
FONT_SHA256 = "2c76254f6fc379fddfce0a7e84fb5385bb135d3e399294f6eeb6680d0365b74b"
FONT = ROOT / "build/NotoSansCJKsc-Regular.otf"
OUT = ROOT / "assets/fonts"
SIZES = (16, 20, 24)

sys.path.insert(0, str(ROOT / "tools"))
import check_glyphs  # noqa: E402


def ensure_font() -> None:
    if FONT.is_file() and hashlib.sha256(FONT.read_bytes()).hexdigest() == FONT_SHA256:
        return
    FONT.parent.mkdir(parents=True, exist_ok=True)
    data = urlopen(FONT_URL, timeout=60).read()
    if hashlib.sha256(data).hexdigest() != FONT_SHA256:
        raise SystemExit("font SHA-256 mismatch; refusing to write")
    FONT.write_bytes(data)
    print(f"downloaded {FONT}")


def collect_codepoints() -> list[int]:
    points = set(range(0x20, 0x7F))
    for path in sorted((ROOT / "main").rglob("*")):
        if path.suffix not in {".c", ".h"}:
            continue
        text = path.read_text(encoding="utf-8")
        for literal in check_glyphs.scan_source(text):
            points.update(p for p in literal.codepoints if p >= 0x80)
    return sorted(points)


def main() -> int:
    ensure_font()
    points = collect_codepoints()
    symbols = "".join(chr(p) for p in points if p >= 0x80)
    OUT.mkdir(parents=True, exist_ok=True)
    for size in SIZES:
        target = OUT / f"gamepad_cjk_{size}.c"
        subprocess.run(
            [
                "npx", "--yes", "lv_font_conv@1.5.3",
                "--font", str(FONT),
                "--range", "0x20-0x7E",
                "--symbols", symbols,
                "--size", str(size),
                "--bpp", "4",
                "--format", "lvgl",
                "--no-compress",
                "--lv-font-name", f"gamepad_cjk_{size}",
                "--lv-include", "lvgl.h",
                "--output", str(target),
            ],
            check=True,
        )
        print(f"generated {target} ({len(points)} codepoints)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
```

- [ ] **步骤 3：生成字体并验证覆盖**

运行：

```bash
python3 tools/generate_gamepad_fonts.py
python3 tools/check_glyphs.py
```

预期：

```text
Glyph coverage: PASS (... non-ASCII code point(s) covered by 3 font(s))
```

如果缺少字形，把字符串加入 UI 文案头文件，重新生成字体并再次检查。

- [ ] **步骤 4：把字体编译进 main 组件**

在 `main/CMakeLists.txt` 的 `idf_component_register(...)` 之后加入：

```cmake
target_sources(${COMPONENT_LIB} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/../assets/fonts/gamepad_cjk_16.c"
    "${CMAKE_CURRENT_LIST_DIR}/../assets/fonts/gamepad_cjk_20.c"
    "${CMAKE_CURRENT_LIST_DIR}/../assets/fonts/gamepad_cjk_24.c"
)
```

- [ ] **步骤 5：加入许可文件**

```bash
mkdir -p licenses
curl -fsSL https://raw.githubusercontent.com/1ikeMcFlurry/esp32c3-iine-gamepad/5838b54fdc49040a931f9fc5272318e0e497ea81/LICENSE -o licenses/LICENSE.esp32c3-iine-gamepad
curl -fsSL https://raw.githubusercontent.com/1ikeMcFlurry/esp32c3-iine-gamepad/5838b54fdc49040a931f9fc5272318e0e497ea81/licenses/OFL-NotoSansCJK.txt -o licenses/OFL-NotoSansCJK.txt
```

- [ ] **步骤 6：在两个 assets README 中记录字体**

在 `assets/README.md` 和中文版中加入 Fonts 条目：

```markdown
| `fonts/gamepad_cjk_16.c`, `fonts/gamepad_cjk_20.c`, `fonts/gamepad_cjk_24.c` | LVGL 4bpp 点阵字体，16/20/24 px | 由 `tools/generate_gamepad_fonts.py` 从 Noto Sans CJK SC（SIL OFL 1.1）生成，源版本 `f8d157532fbfaeda587e826d4cd5b21a49186f7c`，SHA-256 `2c76254f6fc379fddfce0a7e84fb5385bb135d3e399294f6eeb6680d0365b74b`。包含可打印 ASCII 与 `main/gamepad_text.h` 中的中文文案。集成方式：由 `main/CMakeLists.txt` 编译。 |
```

- [ ] **步骤 7：构建固件，证明字体可编译**

运行：

```bash
idf.py build
```

预期：`Project build complete.`

- [ ] **步骤 8：提交**

```bash
git add main/gamepad_text.h tools/generate_gamepad_fonts.py assets/fonts \
  assets/README.md assets/README.zh_CN.md licenses main/CMakeLists.txt
git commit -m "feat(gamepad): add Chinese copy and generated LVGL fonts"
```

---

### 任务 5：实现新的 LVGL 视图

**文件：**
- 新建：`main/gamepad_view.c`、`main/gamepad_view.h`
- 修改：`main/CMakeLists.txt`

**接口：**
- 使用：`gamepad_ui_t`、`TXT_*` 宏、生成的字体。
- 产出：`void gamepad_view_init(void);`
- 产出：`void gamepad_view_update(const gamepad_ui_t *ui, int battery, uint32_t now_ms);`
- 产出：`void gamepad_view_show_error(const char *message);`

**布局常量：**

| 元素 | 位置/尺寸 |
| --- | --- |
| 屏幕 | 240x320，背景 `0xF3F6FA` |
| 标题 | x=16，y=10，宽 120，字体 `gamepad_cjk_20` |
| 徽标 | x=150，y=10，52x24，圆角 7，字体 `gamepad_cjk_16` |
| 电池 | x=206，y=10，宽 28，右对齐，字体 `gamepad_cjk_16` |
| 分隔线 | y=280，x=16，宽 208，1px `0xD1DCE9` |
| 底部文字 1 | y=284，居中，字体 `gamepad_cjk_16` |
| 底部文字 2 | y=302，居中，字体 `gamepad_cjk_16` |
| 空列表文字 | x=14，y=90 与 y=106，宽 212，居中 |
| 设备行 | x=14，y=122 + i*36，212x32，圆角 6 |
| 连接步骤 | 圆 x=32，y=84 + i*40，22x22；文字 x=56，y=84 + i*40 |
| 摇杆圆盘 | 中心 (68,96) 与 (172,96)，64x64 |
| 肩键行 | x=16 + i*53，y=150，50x24 |
| 十字键 | 上 (50,178)、下 (50,226)、左 (24,202)、右 (76,202)，24x24 |
| 面键 | A(206,206)、B(180,232)、X(180,180)、Y(154,206)，26x26 圆 |
| 小按键行 | x=16 + i*53，y=254，50x20 |
| 原始数据格 | x=15 + col*71，y=120 + row*20，68x18 |
| 图形页容器 | x=0，y=62，240x216 |
| 原始页容器 | x=0，y=62，240x216 |

- [ ] **步骤 1：创建 `main/gamepad_view.h`**

```c
#pragma once

#include "gamepad_ui.h"
#include <stdint.h>

void gamepad_view_init(void);
void gamepad_view_update(const gamepad_ui_t *ui, int battery, uint32_t now_ms);
void gamepad_view_show_error(const char *message);
```

- [ ] **步骤 2：创建 `main/gamepad_view.c`**

按以下结构实现。所有 LVGL 调用只能位于 `gamepad_view_init()` 或 `gamepad_view_update()` 内；调用方负责持有 `bsp_lvgl_lock()`。

```c
#include "gamepad_view.h"
#include "gamepad_text.h"
#include "lvgl.h"
#include <stdio.h>
#include <string.h>

LV_FONT_DECLARE(gamepad_cjk_16);
LV_FONT_DECLARE(gamepad_cjk_20);
LV_FONT_DECLARE(gamepad_cjk_24);

#define C_BG    0xF3F6FA
#define C_INK   0x17273E
#define C_MUTED 0x586B83
#define C_BLUE  0x1B5BDD
#define C_PALE  0xDEEAFC
#define C_LINE  0xD1DCE9
#define C_GREEN 0x00775A
#define C_RED   0xB1312A
#define C_WHITE 0xFFFFFF

enum { PAGE_DEVICES, PAGE_CONNECTING, PAGE_LIVE, PAGE_FORGET, PAGE_ERROR, PAGE_COUNT };

static lv_obj_t *s_root;
static lv_obj_t *s_pages[PAGE_COUNT];
static lv_obj_t *s_badge_box[PAGE_COUNT];
static lv_obj_t *s_badge_label[PAGE_COUNT];
static lv_obj_t *s_battery;
static lv_obj_t *s_error_label;
static bool s_error_active;

static lv_obj_t *s_rows[4], *s_row_name[4], *s_row_detail[4], *s_list_empty;
static lv_obj_t *s_conn_name, *s_step_circle[4], *s_step_label[4];
static lv_obj_t *s_live_count, *s_graph, *s_raw;
static lv_obj_t *s_stick_dot[2], *s_stick_label[2];
static lv_obj_t *s_dpad[4], *s_dpad_label[4];
static lv_obj_t *s_face[4], *s_face_label[4];
static lv_obj_t *s_shoulder[4], *s_shoulder_label[4];
static lv_obj_t *s_small[4], *s_small_label[4];
static lv_obj_t *s_raw_summary[2], *s_raw_report;
static lv_obj_t *s_raw_cell[15], *s_raw_text[15];
static lv_obj_t *s_raw_card, *s_raw_title, *s_raw_hint;
static lv_obj_t *s_live_footer_graph, *s_live_footer_raw;
static lv_obj_t *s_forget_name;

static const char *const s_step_text[4] = {
    TXT_STEP_CONNECT, TXT_STEP_SECURE, TXT_STEP_DISCOVER, TXT_STEP_LIVE
};
static const char *const s_shoulder_text[4] = {"L", "R", "ZL", "ZR"};
static const char *const s_small_text[4] = {"-", "+", "L3", "R3"};
static const char *const s_dpad_text[4] = {
    TXT_DPAD_UP, TXT_DPAD_DOWN, TXT_DPAD_RIGHT, TXT_DPAD_LEFT
};
static const char *const s_face_text[4] = {"A", "B", "X", "Y"};
static const int s_face_x[4] = {206, 180, 180, 154};
static const int s_face_y[4] = {214, 240, 188, 214};

static lv_obj_t *box(lv_obj_t *parent, int x, int y, int w, int h,
                     uint32_t color, int radius)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_bg_color(o, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(o, radius, 0);
    lv_obj_set_style_border_width(o, 0, 0);
    lv_obj_set_style_pad_all(o, 0, 0);
    return o;
}

static lv_obj_t *text(lv_obj_t *parent, const char *value, const lv_font_t *font,
                      uint32_t color, int x, int y, int width)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_label_set_text(label, value);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    lv_obj_set_pos(label, x, y);
    if (width > 0) {
        lv_obj_set_width(label, width);
        lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_DOTS);
    }
    return label;
}

static void set_bg_text(lv_obj_t *obj, uint32_t bg, uint32_t fg)
{
    lv_obj_set_style_bg_color(obj, lv_color_hex(bg), 0);
    lv_obj_set_style_text_color(obj, lv_color_hex(fg), 0);
}

static uint32_t button_color(bool down, uint32_t pressed_ms, uint32_t now)
{
    return down ? C_BLUE : (pressed_ms && now - pressed_ms < 600) ? C_PALE : C_WHITE;
}

static void header(lv_obj_t *page, int index, const char *title,
                   const char *badge, uint32_t color)
{
    text(page, title, &gamepad_cjk_20, C_INK, 16, 10, 120);
    s_badge_box[index] = box(page, 150, 10, 52, 24, color, 7);
    s_badge_label[index] = text(s_badge_box[index], badge, &gamepad_cjk_16,
                                C_WHITE, 0, 0, 52);
    lv_obj_center(s_badge_label[index]);
}

static void footer(lv_obj_t *page, const char *line1, const char *line2)
{
    box(page, 16, 280, 208, 1, C_LINE, 0);
    lv_obj_t *a = text(page, line1, &gamepad_cjk_16, C_INK, 16, 284, 208);
    lv_obj_set_style_text_align(a, LV_TEXT_ALIGN_CENTER, 0);
    if (line2) {
        lv_obj_t *b = text(page, line2, &gamepad_cjk_16, C_MUTED, 16, 302, 208);
        lv_obj_set_style_text_align(b, LV_TEXT_ALIGN_CENTER, 0);
    }
}
```

页面构建使用上表布局。每个页面都是 `box(s_root, 0, 0, 240, 320, C_BG, 0)`；把徽标框/标签存入 `s_badge_box[PAGE_*]` 和 `s_badge_label[PAGE_*]`，调用 `header()` 时传入对应页面索引。

- [ ] **步骤 3：实现 `gamepad_view_init()`**

```c
void gamepad_view_init(void)
{
    s_root = lv_obj_create(NULL);
    lv_obj_remove_style_all(s_root);
    lv_obj_set_style_bg_color(s_root, lv_color_hex(C_BG), 0);
    lv_obj_set_style_bg_opa(s_root, LV_OPA_COVER, 0);
    lv_screen_load(s_root);

    for (int i = 0; i < PAGE_COUNT; ++i) {
        s_pages[i] = box(s_root, 0, 0, 240, 320, C_BG, 0);
        lv_obj_add_flag(s_pages[i], LV_OBJ_FLAG_HIDDEN);
    }
    build_devices_page(s_pages[PAGE_DEVICES]);
    build_connecting_page(s_pages[PAGE_CONNECTING]);
    build_live_page(s_pages[PAGE_LIVE]);
    build_forget_page(s_pages[PAGE_FORGET]);
    build_error_page(s_pages[PAGE_ERROR]);

    s_battery = text(s_root, "", &gamepad_cjk_16, C_MUTED, 206, 10, 28);
    lv_obj_set_style_text_align(s_battery, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_remove_flag(s_pages[PAGE_DEVICES], LV_OBJ_FLAG_HIDDEN);
}
```

- [ ] **步骤 4：按以下精确规则实现更新函数**

`gamepad_view_update()`：

```c
void gamepad_view_update(const gamepad_ui_t *ui, int battery, uint32_t now)
{
    if (!s_root) return;
    if (battery >= 0) lv_label_set_text_fmt(s_battery, "%d%%", battery);
    else lv_label_set_text(s_battery, "");
    if (s_error_active) return;

    int page = ui->page == UI_CONNECTING ? PAGE_CONNECTING
             : ui->page == UI_LIVE ? PAGE_LIVE
             : ui->page == UI_FORGET ? PAGE_FORGET
             : PAGE_DEVICES;
    for (int i = 0; i < PAGE_COUNT; ++i) lv_obj_add_flag(s_pages[i], LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(s_pages[page], LV_OBJ_FLAG_HIDDEN);

    if (page == PAGE_DEVICES) update_devices(ui, now);
    else if (page == PAGE_CONNECTING) update_connecting(ui);
    else if (page == PAGE_LIVE) update_live(ui, now);
    else update_forget(ui);
}
```

`update_devices()`：
- 徽标：`ui->error[0]` 时红色 `TXT_BADGE_RETRY`；`strstr(ui->error, "no BLE HID")` 时红色 `TXT_BADGE_UNSUPPORTED`；否则蓝色 `TXT_BADGE_SCANNING`。
- 调用 `gamepad_ui_visible()`，渲染四行窗口：`rows = n + 2`，`first = selected >= 4 ? selected - 3 : 0`。
- `row < n` 时显示设备：`gamepad_ui_display_name()`、地址、RSSI、`TXT_LIST_SAVED`/`TXT_LIST_SELECTABLE`；选中行蓝底白字。
- `row == n` 时显示 `TXT_LIST_REFRESH`。
- `row == n + 1` 时根据 `ui->show_all` 显示 `TXT_LIST_SHOW_ALL` 或 `TXT_LIST_ONLY_GAMEPAD`。
- `n == 0` 时显示 `TXT_LIST_EMPTY` 和 `TXT_LIST_EMPTY2`；否则隐藏。
- `ui->error` 含 `passkey` 时把提示设为 `TXT_ERR_PASSKEY`；否则 `ui->error[0]` 非空时设为 `TXT_ERR_CONNECT`。
- 第 0 行顶部 y=122，每行高 36。

`update_connecting()`：
- `s_conn_name` 设为过滤后的 active peer 名称。
- `step = ui->link == GP_PAIRING ? 1 : ui->link == GP_DISCOVERING ? 2 : ui->link == GP_READY ? 3 : 0`。
- 每一步：`i <= step` 时圆背景 `C_BLUE`，否则 `C_LINE`；文字 `i <= step` 时 `C_WHITE`，否则 `C_MUTED`。

`update_live()`：
- 徽标：非 vendor 用绿色 `TXT_BADGE_CONNECTED`；vendor 时 `protocol_stage == IINE_RECEIVING` 用 `TXT_BADGE_RECEIVING`，`IINE_NO_INPUT`/`IINE_UNKNOWN` 用红色 `TXT_BADGE_ADAPTING`，否则蓝色 `TXT_BADGE_CONNECTED`。
- `TXT_LIVE_COUNT` 使用 `ui->reports` 和 `ui->decoded ? TXT_LIVE_DECODED : TXT_LIVE_RAW`；`ui->reports == 0` 时使用 `TXT_LIVE_WAIT`。
- 根据 `ui->raw_view` 切换 `s_graph` 与 `s_raw`，以及 `s_live_footer_graph`/`s_live_footer_raw`。
- 图形页更新：
  - 左右摇杆使用轴 `0/1` 与 `3/4`，半径 24。圆点位置设为 `(32 + dx - 6, 32 + dy - 6)`。标签用 `TXT_AXIS_FORMAT` 与 `TXT_STICK_LEFT`/`TXT_STICK_RIGHT`；轴不存在时打印 `--`。
  - 十字键：`pad = gamepad_ui_dpad(ui)`；四个框用 `button_color()` 更新，按下文字 `C_WHITE`，否则 `C_INK`。
  - 面键（0..3）、肩键（4..7）、小按键（8..11）：用 `button_color(ui->input.buttons & (1u << i), ui->button_pressed_ms[i], now)` 更新。
- 原始页更新：
  - 摘要：`TXT_RAW_RECEIVED` 使用 `(unsigned long)ui->packets` 和 `(unsigned long)ui->bad_packets`；`TXT_RAW_CHANGED` 使用 `ui->reports` 和 `ui->raw_length`；`TXT_RAW_REPORT` 使用 `ui->report_id` 和 `ui->raw_length`。
  - i 从 0 到 14：`i < ui->raw_length` 为存在；存在且 `ui->changed_ms[i] && now - ui->changed_ms[i] < 700` 为变化；变化时格子背景 `C_BLUE`，否则 `C_WHITE`；变化时文字白色，存在时墨色，缺失时灰色。
  - 阶段卡：`!ui->vendor` 时，`ui->reports && !ui->decoded` 使用 `TXT_RAW_UNKNOWN_TITLE`/`TXT_RAW_UNKNOWN_HINT`，否则使用 `TXT_RAW_TITLE`/`TXT_FOOTER_RAW_HINT`。否则把 `IINE_CAPABILITIES`、`IINE_STARTING`、`IINE_WAITING`、`IINE_RECEIVING`、`IINE_NO_INPUT`、`IINE_UNKNOWN` 映射到对应的 `TXT_STAGE_*` 标题/提示。`ui->decoded` 为真时使用 `TXT_STAGE_RECEIVING` 和 `TXT_STAGE_CHANGED`。

`update_forget()`：用过滤后的 `ui->active.name` 设置 `s_forget_name`。

`gamepad_view_show_error()`：

```c
void gamepad_view_show_error(const char *message)
{
    if (!s_root) return;
    s_error_active = true;
    for (int i = 0; i < PAGE_COUNT; ++i) lv_obj_add_flag(s_pages[i], LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(s_pages[PAGE_ERROR], LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(s_error_label, message ? message : TXT_ERR_BLE);
}
```

- [ ] **步骤 5：把视图源文件加入 `main/CMakeLists.txt`**

在 `SRCS` 中加入 `"gamepad_view.c"`。

- [ ] **步骤 6：构建固件并修复编译错误**

运行：

```bash
idf.py build
```

预期：`Project build complete.`

- [ ] **步骤 7：提交**

```bash
git add main/gamepad_view.c main/gamepad_view.h main/CMakeLists.txt
git commit -m "feat(gamepad): add LVGL Chinese gamepad interface"
```

---

### 任务 6：接入手柄专用应用并移除 demo 源文件

**文件：**
- 修改：`main/main.c`
- 修改：`main/CMakeLists.txt`

**接口：**
- 使用：`gamepad_hid_start()`、`gamepad_hid_command()`、`gamepad_ui_*`、`gamepad_view_*`、`bsp_*`。
- 产出：最终固件入口。

- [ ] **步骤 1：用以下应用替换 `main/main.c`**

```c
#include "bsp_battery.h"
#include "bsp_button.h"
#include "bsp_display.h"
#include "bsp_i2c.h"
#include "gamepad_hid.h"
#include "gamepad_text.h"
#include "gamepad_ui.h"
#include "gamepad_view.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

static const char *TAG = "gamepad";
#define APP_QUEUE_DEPTH 32
#define APP_TICK_MS 50

typedef enum { APP_MSG_BLE, APP_MSG_KEY } app_msg_type_t;
typedef struct {
    app_msg_type_t type;
    union {
        gamepad_event_t ble;
        struct { bsp_btn_t btn; bsp_btn_ev_t ev; } key;
    } u;
} app_msg_t;

static QueueHandle_t s_queue;
static gamepad_ui_t s_ui;
static int s_battery = -1;
static uint32_t s_battery_ms;
static portMUX_TYPE s_drop_lock = portMUX_INITIALIZER_UNLOCKED;
static unsigned s_drops;

static void note_drop(void)
{
    portENTER_CRITICAL(&s_drop_lock);
    ++s_drops;
    portEXIT_CRITICAL(&s_drop_lock);
}

static uint32_t now_ms(void) { return (uint32_t)(esp_timer_get_time() / 1000); }

static void on_gamepad_event(const gamepad_event_t *event)
{
    app_msg_t msg = { .type = APP_MSG_BLE };
    msg.u.ble = *event;
    if (xQueueSend(s_queue, &msg, 0) != pdTRUE) note_drop();
}

static void on_key(bsp_btn_t btn, bsp_btn_ev_t ev, void *user)
{
    (void)user;
    app_msg_t msg = { .type = APP_MSG_KEY };
    msg.u.key.btn = btn;
    msg.u.key.ev = ev;
    if (xQueueSend(s_queue, &msg, 0) != pdTRUE) note_drop();
}

static void refresh(uint32_t now)
{
    if (now - s_battery_ms >= 1000) {
        s_battery = bsp_battery_soc();
        s_battery_ms = now;
    }
    if (bsp_lvgl_lock(100)) {
        gamepad_view_update(&s_ui, s_battery, now);
        bsp_lvgl_unlock();
    }
}

static int key_index(bsp_btn_t btn, bsp_btn_ev_t ev, bool *long_press)
{
    *long_press = ev == BSP_BTN_LONG;
    if (ev != BSP_BTN_CLICK && ev != BSP_BTN_LONG) return -1;
    if (btn == BSP_BTN_UP) return 0;
    if (btn == BSP_BTN_DOWN) return 1;
    if (btn == BSP_BTN_OK) return 2;
    return -1;
}

static void app_task(void *arg)
{
    (void)arg;
    for (;;) {
        app_msg_t msg;
        bool got = xQueueReceive(s_queue, &msg, pdMS_TO_TICKS(APP_TICK_MS)) == pdTRUE;
        uint32_t now = now_ms();
        if (got && msg.type == APP_MSG_BLE) {
            if (msg.u.ble.type != GAMEPAD_STATUS) gamepad_ui_event(&s_ui, &msg.u.ble, now);
        } else if (got && msg.type == APP_MSG_KEY) {
            bool long_press = false;
            int key = key_index(msg.u.key.btn, msg.u.key.ev, &long_press);
            if (key >= 0) {
                ui_action_t action = gamepad_ui_key(&s_ui, key, long_press);
                if (action.send &&
                    !gamepad_hid_command(action.command, &action.peer)) {
                    ESP_LOGW(TAG, "BLE command queue busy");
                }
            }
        }
        refresh(now);
        unsigned drops;
        portENTER_CRITICAL(&s_drop_lock);
        drops = s_drops;
        s_drops = 0;
        portEXIT_CRITICAL(&s_drop_lock);
        if (drops) ESP_LOGW(TAG, "%u app events dropped", drops);
    }
}

void app_main(void)
{
    ESP_LOGI(TAG, "Folo Gamepad starting");

    bsp_i2c_init();
    bsp_i2c_scan();
    if (bsp_display_init() != ESP_OK || !bsp_lvgl_init()) {
        ESP_LOGE(TAG, "display init failed");
        return;
    }
    bsp_display_backlight(100);

    s_queue = xQueueCreate(APP_QUEUE_DEPTH, sizeof(app_msg_t));
    if (!s_queue) {
        ESP_LOGE(TAG, "queue allocation failed");
        return;
    }
    if (bsp_button_init(on_key, NULL) != ESP_OK) {
        ESP_LOGE(TAG, "button init failed");
        if (bsp_lvgl_lock(1000)) {
            gamepad_view_init();
            gamepad_view_show_error(TXT_ERR_BUTTON);
            bsp_lvgl_unlock();
        }
        return;
    }
    (void)bsp_battery_init();
    gamepad_ui_init(&s_ui);

    if (!bsp_lvgl_lock(1000)) {
        ESP_LOGE(TAG, "LVGL lock failed");
        return;
    }
    gamepad_view_init();
    bsp_lvgl_unlock();

    if (xTaskCreate(app_task, "gamepad_app", 6144, NULL, 5, NULL) != pdPASS) {
        ESP_LOGE(TAG, "app task failed");
        return;
    }

    esp_err_t err = gamepad_hid_start(on_gamepad_event);
    if (err != ESP_OK) {
        if (bsp_lvgl_lock(1000)) {
            gamepad_view_show_error(TXT_ERR_BLE);
            bsp_lvgl_unlock();
        }
        ESP_LOGE(TAG, "BLE start failed: %s", esp_err_to_name(err));
    }
}
```

- [ ] **步骤 2：从 `main/CMakeLists.txt` 移除旧 demo 源文件**

`SRCS` 列表必须变为：

```cmake
idf_component_register(
    SRCS "main.c"
         "gamepad_hid.c"
         "iine_link.c"
         "iine_protocol.c"
         "hid_input.c"
         "gamepad_ui.c"
         "gamepad_view.c"
    INCLUDE_DIRS "."
    REQUIRES bsp bt esp_hw_support esp_timer nvs_flash
)
```

保留三个字体的 `target_sources` 块。不要删除旧 `demo_*.c` 文件。

- [ ] **步骤 3：构建固件**

运行：

```bash
idf.py build
```

预期：`Project build complete.`。若出现未解析符号、栈警告或 NimBLE 功能缺失，先排查再继续。

- [ ] **步骤 4：运行静态门禁**

运行：

```bash
./tools/validate.sh --static
```

预期：`Host tests: PASS` 和 `Glyph coverage: PASS`。提交前修复编译或覆盖失败。

- [ ] **步骤 5：提交**

```bash
git add main/main.c main/CMakeLists.txt
git commit -m "feat(gamepad): boot directly into the gamepad application"
```

---

### 任务 7：运行完整门禁并交接真机测试

**文件：**
- 无计划内源码修改。修复门禁发现的回归。

- [ ] **步骤 1：运行完整仓库门禁**

运行：

```bash
./tools/validate.sh
```

预期：

```text
Host tests: PASS
Firmware build: PASS
```

- [ ] **步骤 2：检查固件体积与堆预算**

运行：

```bash
idf.py size-components
idf.py size-files
```

记录应用体积、字体体积和最大组件。确认 factory 分区仍能容纳，内部 RAM 对 NimBLE + LVGL 有合理余量。

- [ ] **步骤 3：在声称完成前请求真机测试**

先报告自动化结果：

```text
Build: PASS
Host tests: PASS
Device tests: NOT RUN
Unverified: L1241 扫描/配对/输入、中文渲染、绑定持久化、HID 回退
```

然后请求用户明确批准烧录并测试设备。遵循 [真机测试交接](../../development/ai-guide.md#offer-on-device-testing)。没有完成真机矩阵时不得声称 `Device tests: PASS`。

- [ ] **步骤 4：若真机测试获批，执行以下矩阵**

1. 启动进入设备列表；电池百分比正常，读数不可用时不显示数字。
2. L1241 进入配对 + A 模式后显示为 `IINE GAMEPAD`；连接完成四步握手。
3. 双摇杆、十字键、A/B/X/Y、L/R/ZL/ZR、-/+/L3/R3 响应；释放清除；短按有浅蓝提示。
4. 短按确定切换图形/原始页；变化字节高亮；计数更新。
5. 长按确定断开并回列表；重新扫描正常。
6. 重启后选择已保存设备，确认绑定恢复且无需重新配对。
7. 已保存设备长按确定进入取消配对；确认后需要重新配对。
8. 未知身份或 HID 映射失败时只显示原始诊断。
9. 所有中文页面无缺字方框；连续操作数分钟无看门狗复位或内存耗尽。
10. 若有标准 BLE HID 手柄，验证 HID 路径；否则保留在 `Unverified`。

- [ ] **步骤 5：提交门禁或真机修复**

```bash
git add <changed files>
git commit -m "fix(gamepad): resolve validation and device-test findings"
```

---

## 自检

- 规格覆盖：专用应用、L1241 私有 + HID 回退、扫描/连接、实时视图、原始诊断、持久化、手动重连、中文 UI、无 USB 桥接、BSP 不变、测试、许可、真机交接，均已映射到任务 1-7。
- 占位符扫描：没有 `TBD`、`TODO` 或“补充错误处理”等步骤。LVGL 视图任务给出了精确布局常量、API 和更新规则；重复控件创建使用具体辅助函数，而不是省略行为。
- 类型一致性：`gamepad_hid_start` 返回 `esp_err_t`；`gamepad_ui_key` 返回带内嵌 `peer` 的 `ui_action_t`；`gamepad_hid_command` 接收 `const gamepad_peer_t *`；视图消费 `gamepad_ui_t` 和 `TXT_*` 宏。英文版使用 `\uXXXX` 转义，中文版保留可读文案。
