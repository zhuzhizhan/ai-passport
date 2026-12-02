<p align="right">
  <a href="2026-12-02-iine-gamepad-app.zh_CN.md">简体中文</a> · <strong>English</strong>
</p>

# IINE L1241 Gamepad Application Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Replace the baseline hardware-test firmware with a dedicated Chinese gamepad application that connects an IINE L1241 over its measured private BLE protocol, with a generic BLE HID fallback, live input visualization, raw diagnostics, and bond persistence.

**Architecture:** Port the reference repository's pure protocol/decoder modules, BLE host modules, and UI state machine. Replace its direct LCD renderer with a new LVGL view. Keep the BSP unchanged. Run one NimBLE host for the application lifetime and feed LVGL from a single app task.

**Tech Stack:** ESP-IDF 5.5.3, ESP32-C3, NimBLE (central + observer + GATT client/server + bonding), LVGL 9.5, FreeRTOS, host C tests, Python gates.

## Global Constraints

- Target ESP32-C3, 8 MB Flash, no PSRAM, ESP-IDF 5.5.3.
- Do not change `components/bsp` public APIs, `bsp_pins.h`, or `partitions.csv`.
- Do not implement USB HID bridging: ESP32-C3 has USB Serial/JTAG only, not USB OTG.
- Do not auto-connect devices; every connection starts from an explicit key press.
- Keep `demo_*.c`, `ui_pixel*.c`, and `demo_navigation.c` in the repository but remove them from firmware sources.
- All LVGL access outside the LVGL task must hold `bsp_lvgl_lock()`.
- BLE callbacks and button callbacks only enqueue bounded messages; never block, never touch LVGL.
- Never erase NVS automatically on initialization failure.
- Do not edit `docs/CHANGELOG.md` or `docs/CHANGELOG.zh_CN.md`.
- The exact Chinese UI copy is normative in the linked `zh_CN` plan. This English plan keeps Markdown CJK-free as required by `tools/check_repo.py`; the C header below uses `\uXXXX` escapes for the same copy.
- Every Chinese display string must be covered by the generated LVGL font and pass `tools/check_glyphs.py`.
- Reference source is pinned to commit `5838b54fdc49040a931f9fc5272318e0e497ea81`; keep its MIT notice under `licenses/`.

---

## File Structure

- `main/iine_protocol.c/.h` — pure IINE frame codec and incremental input decoder.
- `main/hid_input.c/.h` — pure standard HID descriptor parser and decoder.
- `main/gamepad_ui.c/.h` — pure application state machine.
- `main/gamepad_hid.c/.h` — NimBLE central/HID host, scanning, connections, bonding, commands.
- `main/iine_link.c/.h` — IINE private handshake and keepalive.
- `main/gamepad_text.h` — Chinese display copy macros.
- `main/gamepad_view.c/.h` — LVGL pages and widget updates.
- `main/main.c` — boot, BSP init, app queues/task, BLE startup.
- `assets/fonts/gamepad_cjk_16.c`, `_20.c`, `_24.c` — generated LVGL fonts.
- `tools/generate_gamepad_fonts.py` — reproducible font generator.
- `licenses/LICENSE.esp32c3-iine-gamepad`, `licenses/OFL-NotoSansCJK.txt` — third-party notices.
- `tests/test_iine_protocol.c`, `tests/test_hid_input.c`, `tests/test_gamepad_ui.c`, `tests/fixtures/l1241_fw2702_input.txt` — host tests.
- `tools/validate.sh` — add the new host-test commands.

---

### Task 1: Port pure protocol and HID codecs with host tests

**Files:**
- Create: `main/iine_protocol.c`, `main/iine_protocol.h`
- Create: `main/hid_input.c`, `main/hid_input.h`
- Create: `tests/test_iine_protocol.c`, `tests/test_hid_input.c`
- Create: `tests/fixtures/l1241_fw2702_input.txt`
- Modify: `tools/validate.sh`

**Interfaces:**
- Produces: `iine_packet_build()`, `iine_packet_parse()`, `iine_request_allowed()`, `iine_input_decode()`, `hid_input_parse()`, `hid_input_decode()` exactly as defined by the reference headers.
- Produces: `hine_packet_t` with `opcode`, `serial`, `length`, `payload[15]`.
- Produces: `hid_input_state_t` with `buttons`, `axes[6]`, `axes_present`, `hat`, `dpad`.

- [ ] **Step 1: Write the failing tests first**

```bash
mkdir -p tests/fixtures
curl -fsSL https://raw.githubusercontent.com/1ikeMcFlurry/esp32c3-iine-gamepad/5838b54fdc49040a931f9fc5272318e0e497ea81/tests/test_iine_protocol.c -o tests/test_iine_protocol.c
curl -fsSL https://raw.githubusercontent.com/1ikeMcFlurry/esp32c3-iine-gamepad/5838b54fdc49040a931f9fc5272318e0e497ea81/tests/test_hid_input.c -o tests/test_hid_input.c
curl -fsSL https://raw.githubusercontent.com/1ikeMcFlurry/esp32c3-iine-gamepad/5838b54fdc49040a931f9fc5272318e0e497ea81/tests/fixtures/l1241_fw2702_input.txt -o tests/fixtures/l1241_fw2702_input.txt
```

- [ ] **Step 2: Add the tests to the static gate**

In `tools/validate.sh`, inside `run_static_checks()` before the Python test block, add:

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

- [ ] **Step 3: Run the tests and confirm they fail on missing headers**

Run:

```bash
cc -std=c11 -Wall -Wextra -Werror -Imain tests/test_iine_protocol.c main/iine_protocol.c -o /tmp/test_iine_protocol
```

Expected: FAIL with `main/iine_protocol.c: No such file or directory`.

- [ ] **Step 4: Vendor the pinned pure implementations**

```bash
curl -fsSL https://raw.githubusercontent.com/1ikeMcFlurry/esp32c3-iine-gamepad/5838b54fdc49040a931f9fc5272318e0e497ea81/main/iine_protocol.c -o main/iine_protocol.c
curl -fsSL https://raw.githubusercontent.com/1ikeMcFlurry/esp32c3-iine-gamepad/5838b54fdc49040a931f9fc5272318e0e497ea81/main/iine_protocol.h -o main/iine_protocol.h
curl -fsSL https://raw.githubusercontent.com/1ikeMcFlurry/esp32c3-iine-gamepad/5838b54fdc49040a931f9fc5272318e0e497ea81/main/hid_input.c -o main/hid_input.c
curl -fsSL https://raw.githubusercontent.com/1ikeMcFlurry/esp32c3-iine-gamepad/5838b54fdc49040a931f9fc5272318e0e497ea81/main/hid_input.h -o main/hid_input.h
```

Add this attribution line at the top of each ported `.c`/`.h` file:

```c
/* Ported from 1ikeMcFlurry/esp32c3-iine-gamepad (MIT); see licenses/LICENSE.esp32c3-iine-gamepad. */
```

- [ ] **Step 5: Run both tests and confirm they pass**

Run:

```bash
cc -std=c11 -Wall -Wextra -Werror -Imain tests/test_iine_protocol.c main/iine_protocol.c -o /tmp/test_iine_protocol
/tmp/test_iine_protocol tests/fixtures/l1241_fw2702_input.txt
cc -std=c11 -Wall -Wextra -Werror -Imain tests/test_hid_input.c main/hid_input.c -o /tmp/test_hid_input
/tmp/test_hid_input
```

Expected output includes:

```text
IINE codec: captured exchange, corruption/truncation, bounds, request allowlist passed
L1241 replay: 358 captured packets, 12 buttons/release, dpad, 6 axes [0,255] passed
PASS: HID reports, bit fields, signed axes, report IDs, collections, malformed maps, 20000 random maps
```

- [ ] **Step 6: Commit**

```bash
git add main/iine_protocol.c main/iine_protocol.h main/hid_input.c main/hid_input.h \
  tests/test_iine_protocol.c tests/test_hid_input.c tests/fixtures/l1241_fw2702_input.txt tools/validate.sh
git commit -m "feat(gamepad): port IINE codec and HID decoder with host tests"
```

---

### Task 2: Port the pure gamepad UI state machine

**Files:**
- Create: `main/gamepad_ui.c`, `main/gamepad_ui.h`
- Create: `tests/test_gamepad_ui.c`
- Modify: `tools/validate.sh`

**Interfaces:**
- Consumes: types from `gamepad_hid.h` and `hid_input.h` (`gamepad_event_t`, `gamepad_peer_t`, `hid_input_state_t`).
- Produces: `gamepad_ui_init()`, `gamepad_ui_event()`, `gamepad_ui_key()`, `gamepad_ui_visible()`, `gamepad_ui_axis()`, `gamepad_ui_dpad()`.
- Produces: `void gamepad_ui_display_name(const char *src, char *dst, size_t size);` for the runtime ASCII-filter contract.
- Removes: `gamepad_ui_render()` from this project; the LVGL view replaces it.

- [ ] **Step 1: Vendor the reference test, then remove its renderer test**

```bash
curl -fsSL https://raw.githubusercontent.com/1ikeMcFlurry/esp32c3-iine-gamepad/5838b54fdc49040a931f9fc5272318e0e497ea81/tests/test_gamepad_ui.c -o tests/test_gamepad_ui.c
```

In `tests/test_gamepad_ui.c`:

1. Delete the whole `test_render(void)` function. It references the removed direct-renderer API and is not part of the LVGL design.
2. Delete `test_render();` from `main()`.
3. Add this test before `main()`:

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

4. Call `test_display_name();` from `main()`.

- [ ] **Step 2: Add the UI test to `tools/validate.sh`**

Append inside `run_static_checks()`:

```bash
    "${CC:-cc}" -std=c11 -Wall -Wextra -Werror -Imain \
        tests/test_gamepad_ui.c main/gamepad_ui.c \
        -o "${test_dir}/test_gamepad_ui"
    "${test_dir}/test_gamepad_ui"
```

- [ ] **Step 3: Run the test and confirm it fails on missing header**

Run:

```bash
cc -std=c11 -Wall -Wextra -Werror -Imain tests/test_gamepad_ui.c main/gamepad_ui.c -o /tmp/test_gamepad_ui
```

Expected: FAIL with `main/gamepad_ui.c: No such file or directory`.

- [ ] **Step 4: Vendor the UI state machine and adapt it**

```bash
curl -fsSL https://raw.githubusercontent.com/1ikeMcFlurry/esp32c3-iine-gamepad/5838b54fdc49040a931f9fc5272318e0e497ea81/main/gamepad_ui.c -o main/gamepad_ui.c
curl -fsSL https://raw.githubusercontent.com/1ikeMcFlurry/esp32c3-iine-gamepad/5838b54fdc49040a931f9fc5272318e0e497ea81/main/gamepad_ui.h -o main/gamepad_ui.h
```

Apply these exact edits:

1. In `main/gamepad_ui.h`, delete the line:

```c
void gamepad_ui_render(const gamepad_ui_t *ui, uint32_t now, uint16_t *pixels, int y, int height);
```

2. Add to `main/gamepad_ui.h` after `gamepad_ui_dpad`:

```c
/* Copy a BLE name into a display-safe ASCII string; unsupported bytes become '?'. */
void gamepad_ui_display_name(const char *src, char *dst, size_t size);
```

3. Append to `main/gamepad_ui.c`:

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

4. Add the attribution header to both files.

- [ ] **Step 5: Run the UI test and confirm it passes**

Run:

```bash
cc -std=c11 -Wall -Wextra -Werror -Imain tests/test_gamepad_ui.c main/gamepad_ui.c -o /tmp/test_gamepad_ui
/tmp/test_gamepad_ui
```

Expected:

```text
UI tests passed: selection, forget/cancel, capacity, axes, hat, disconnect, stripe bounds
```

- [ ] **Step 6: Commit**

```bash
git add main/gamepad_ui.c main/gamepad_ui.h tests/test_gamepad_ui.c tools/validate.sh
git commit -m "feat(gamepad): port pure UI state machine and ASCII name filter"
```

---

### Task 3: Port the BLE host and IINE private link

**Files:**
- Create: `main/gamepad_hid.c`, `main/gamepad_hid.h`
- Create: `main/iine_link.c`, `main/iine_link.h`
- Modify: `main/CMakeLists.txt` (add sources; keep the old sources for now)
- Modify: `sdkconfig.defaults`

**Interfaces:**
- Consumes: `hid_input_*`, `iine_*`, `gamepad_event_t`, `gamepad_peer_t`.
- Produces: `esp_err_t gamepad_hid_start(gamepad_event_cb_t callback);`
- Produces: `bool gamepad_hid_command(gamepad_command_t command, const gamepad_peer_t *peer);`
- Produces: `void iine_link_init(...)`, `void iine_link_start(...)`, `bool iine_link_notification(...)`, `bool iine_link_disconnect(void)`, `void iine_link_reset(void)`.

- [ ] **Step 1: Vendor the BLE modules**

```bash
curl -fsSL https://raw.githubusercontent.com/1ikeMcFlurry/esp32c3-iine-gamepad/5838b54fdc49040a931f9fc5272318e0e497ea81/main/gamepad_hid.c -o main/gamepad_hid.c
curl -fsSL https://raw.githubusercontent.com/1ikeMcFlurry/esp32c3-iine-gamepad/5838b54fdc49040a931f9fc5272318e0e497ea81/main/gamepad_hid.h -o main/gamepad_hid.h
curl -fsSL https://raw.githubusercontent.com/1ikeMcFlurry/esp32c3-iine-gamepad/5838b54fdc49040a931f9fc5272318e0e497ea81/main/iine_link.c -o main/iine_link.c
curl -fsSL https://raw.githubusercontent.com/1ikeMcFlurry/esp32c3-iine-gamepad/5838b54fdc49040a931f9fc5272318e0e497ea81/main/iine_link.h -o main/iine_link.h
```

- [ ] **Step 2: Adapt the public header**

In `main/gamepad_hid.h`, add `#include "esp_err.h"` and change the start declaration:

```c
esp_err_t gamepad_hid_start(gamepad_event_cb_t callback);
```

Remove any Kconfig-only macros from the header if present. Keep `GAMEPAD_MAX_PEERS`, event enums, peer type, and command enums unchanged.

- [ ] **Step 3: Adapt `gamepad_hid.c` to this project**

Add near the top:

```c
#define GAMEPAD_NVS_NAMESPACE "iine_app"
```

Replace every `nvs_open("iine_demo", ...)` with `nvs_open(GAMEPAD_NVS_NAMESPACE, ...)`.

Replace the entire `name_matches()` function with:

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

Remove the `CONFIG_IINE_PEER_ADDRESS` block and the `s_filter_address`/`s_have_address` variables and their filter check in `scan_result()`. The application has no address filter.

Replace `gamepad_hid_start()` with this error-returning version (keep the existing body details for NVS load, security, callouts, and `iine_link_init`):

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

Add the attribution header to all four ported files.

- [ ] **Step 4: Update BLE configuration in `sdkconfig.defaults`**

Replace the existing Bluetooth block with:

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

- [ ] **Step 5: Add the sources to `main/CMakeLists.txt`**

Add `"gamepad_hid.c" "iine_link.c"` to the existing `SRCS` list. Keep the old demo sources for this task.

- [ ] **Step 6: Build firmware to prove the modules compile**

Run:

```bash
idf.py set-target esp32c3
idf.py build
```

Expected: `Project build complete.` If the symbol `ble_store_config_init` is missing, add `CONFIG_BT_NIMBLE_NVS_PERSIST=y` and clean-reconfigure.

- [ ] **Step 7: Commit**

```bash
git add main/gamepad_hid.c main/gamepad_hid.h main/iine_link.c main/iine_link.h \
  main/CMakeLists.txt sdkconfig.defaults
git commit -m "feat(gamepad): port NimBLE host and IINE private link"
```

---

### Task 4: Add Chinese copy, generate LVGL fonts, and record licenses

**Files:**
- Create: `main/gamepad_text.h`
- Create: `tools/generate_gamepad_fonts.py`
- Create: `assets/fonts/gamepad_cjk_16.c`, `_20.c`, `_24.c`
- Create: `licenses/LICENSE.esp32c3-iine-gamepad`, `licenses/OFL-NotoSansCJK.txt`
- Modify: `main/CMakeLists.txt`
- Modify: `assets/README.md`, `assets/README.zh_CN.md`

**Interfaces:**
- Produces: font symbols `gamepad_cjk_16`, `gamepad_cjk_20`, `gamepad_cjk_24`.
- Produces: `TXT_*` macros consumed by `gamepad_view.c` and `main.c`.

- [ ] **Step 1: Create `main/gamepad_text.h`**

Use the exact Chinese values from the linked `zh_CN` plan Task 4. The English file below uses `\uXXXX` escapes for the same characters so this Markdown stays CJK-free; C compilers decode them to UTF-8 string literals.

```c
#pragma once

#define TXT_APP_TITLE "\u826f\u503c\u624b\u67c4"
#define TXT_CONNECT_TITLE "\u8fde\u63a5\u624b\u67c4"
#define TXT_LIVE_TITLE "\u624b\u67c4\u6d4b\u8bd5"
#define TXT_RAW_TITLE "\u539f\u59cb\u6570\u636e"
#define TXT_FORGET_TITLE "\u53d6\u6d88\u914d\u5bf9"
#define TXT_BADGE_SCANNING "\u641c\u7d22\u4e2d"
#define TXT_BADGE_RETRY "\u91cd\u8bd5"
#define TXT_BADGE_UNSUPPORTED "\u4e0d\u652f\u6301"
#define TXT_BADGE_PAIRING "\u914d\u5bf9\u4e2d"
#define TXT_BADGE_CONNECTED "\u5df2\u8fde\u63a5"
#define TXT_BADGE_LIVE "\u5b9e\u65f6"
#define TXT_BADGE_CONFIRM "\u786e\u8ba4"
#define TXT_BADGE_RECEIVING "\u6709\u6570\u636e"
#define TXT_BADGE_ADAPTING "\u5f85\u9002\u914d"
#define TXT_BADGE_ERROR "\u9519\u8bef"
#define TXT_LIST_HINT "\u624b\u67c4\uff1a\u957f\u6309 \u914d\u5bf9\u952e + A \u7ea6 3 \u79d2"
#define TXT_LIST_HINT2 "\u9009\u62e9 IINE GAMEPAD \u8fdb\u884c\u9002\u914d"
#define TXT_LIST_EMPTY "\u7b49\u5f85\u624b\u67c4\u51fa\u73b0"
#define TXT_LIST_EMPTY2 "\u4e5f\u53ef\u5207\u6362\u67e5\u770b\u6240\u6709\u84dd\u7259\u8bbe\u5907"
#define TXT_LIST_REFRESH "\u5237\u65b0\u8bbe\u5907\u5217\u8868"
#define TXT_LIST_SHOW_ALL "\u67e5\u770b\u6240\u6709\u84dd\u7259\u8bbe\u5907"
#define TXT_LIST_ONLY_GAMEPAD "\u53ea\u770b\u624b\u67c4\u8bbe\u5907"
#define TXT_LIST_SAVED "\u5df2\u914d\u5bf9"
#define TXT_LIST_SELECTABLE "\u53ef\u9009\u62e9"
#define TXT_LIST_SAVED_DETAIL "\u5df2\u4fdd\u5b58 / \u5524\u9192\u540e\u91cd\u8fde"
#define TXT_LIST_LOST_DETAIL "\u672a\u518d\u53d1\u73b0 / \u53ef\u91cd\u8bd5"
#define TXT_FOOTER_LIST "\u4e0a\u4e0b\u9009\u62e9 \u00b7 \u786e\u5b9a\u8fde\u63a5"
#define TXT_FOOTER_UNPAIR "\u5df2\u914d\u5bf9\u8bbe\u5907\uff1a\u957f\u6309\u786e\u5b9a\u53ef\u53d6\u6d88\u914d\u5bf9"
#define TXT_FOOTER_CONNECT "\u8bf7\u4fdd\u6301\u624b\u67c4\u5728\u914d\u5bf9\u6a21\u5f0f"
#define TXT_FOOTER_CANCEL "\u957f\u6309\u786e\u5b9a\uff1a\u53d6\u6d88\u5e76\u8fd4\u56de"
#define TXT_FOOTER_LIVE "\u77ed\u6309\u6570\u636e\u9875 \u00b7 \u957f\u6309\u65ad\u5f00\u8fd4\u56de"
#define TXT_FOOTER_RAW "\u77ed\u6309\u56fe\u5f62\u9875 \u00b7 \u957f\u6309\u65ad\u5f00\u8fd4\u56de"
#define TXT_FOOTER_PRESS "\u84dd\u8272\u4e3a\u6309\u4f4f \u00b7 \u6d45\u84dd\u4e3a\u521a\u6309\u8fc7"
#define TXT_FOOTER_RAW_HINT "\u5f53\u524d\u663e\u793a\u539f\u59cb\u8f93\u5165\u5b57\u8282"
#define TXT_STEP_CONNECT "\u8fde\u63a5\u84dd\u7259\u8bbe\u5907"
#define TXT_STEP_SECURE "\u914d\u5bf9\u5e76\u5efa\u7acb\u52a0\u5bc6"
#define TXT_STEP_DISCOVER "\u8bfb\u53d6\u624b\u67c4\u8f93\u5165\u670d\u52a1"
#define TXT_STEP_LIVE "\u8fdb\u5165\u5b9e\u65f6\u64cd\u4f5c\u754c\u9762"
#define TXT_STICK_LEFT "\u5de6"
#define TXT_STICK_RIGHT "\u53f3"
#define TXT_AXIS_FORMAT "%s %ld / %ld"
#define TXT_DPAD_UP "\u4e0a"
#define TXT_DPAD_DOWN "\u4e0b"
#define TXT_DPAD_RIGHT "\u53f3"
#define TXT_DPAD_LEFT "\u5de6"
#define TXT_DPAD_LABEL "\u65b9\u5411\u952e"
#define TXT_BUTTON_LABEL "\u6309\u952e"
#define TXT_BUTTON_HINT "\u6309\u4e0b\u5373\u9ad8\u4eae"
#define TXT_LIVE_COUNT "\u8f93\u5165 #%lu  %s"
#define TXT_RAW_RECEIVED "\u63a5\u6536 %lu  \u6821\u9a8c\u5931\u8d25 %lu"
#define TXT_RAW_REPORT "Report %u / %u bytes"
#define TXT_RAW_CHANGED "\u6570\u636e\u53d8\u5316 %lu  /  %u bytes"
#define TXT_LIVE_WAIT "\u7b49\u5f85\u64cd\u4f5c"
#define TXT_LIVE_DECODED "\u5b9e\u65f6\u663e\u793a"
#define TXT_LIVE_RAW "\u539f\u59cb\u6570\u636e"
#define TXT_RAW_UNKNOWN_TITLE "\u5df2\u6536\u5230\u672a\u8bc6\u522b\u7684\u8f93\u5165"
#define TXT_RAW_UNKNOWN_HINT "\u8bf7\u5207\u6362\u624b\u67c4\u6a21\u5f0f\u540e\u91cd\u65b0\u8fde\u63a5"
#define TXT_STAGE_IDENTIFY "\u6b63\u5728\u8bc6\u522b\u79c1\u6709\u534f\u8bae"
#define TXT_STAGE_KEEP "\u8bf7\u4fdd\u6301\u624b\u67c4\u5f00\u542f"
#define TXT_STAGE_CAPS "\u534f\u8bae\u5df2\u8bc6\u522b\uff0c\u67e5\u8be2\u80fd\u529b"
#define TXT_STAGE_STARTING "\u6b63\u5728\u5f00\u542f\u6309\u952e\u6d4b\u8bd5"
#define TXT_STAGE_WAITING "\u7b49\u5f85\u624b\u67c4\u64cd\u4f5c\u6570\u636e"
#define TXT_STAGE_MOVE "\u8bf7\u6309\u952e\u3001\u79fb\u52a8\u6447\u6746\u89c2\u5bdf\u53d8\u5316"
#define TXT_STAGE_RECEIVING "\u5df2\u6536\u5230\u5b9e\u65f6\u6570\u636e"
#define TXT_STAGE_CHANGED "\u5b57\u8282\u53d8\u5316\u4f1a\u4eae\u8d77\uff0c\u6620\u5c04\u5f85\u786e\u8ba4"
#define TXT_STAGE_NO_INPUT "\u5df2\u8fde\u63a5\uff0c\u5c1a\u65e0\u8f93\u5165\u6570\u636e"
#define TXT_STAGE_NO_INPUT_HINT "\u6309\u952e\u540e\u4ecd\u65e0\u53d8\u5316\u5219\u9700\u7ee7\u7eed\u9002\u914d"
#define TXT_STAGE_UNKNOWN "\u79c1\u6709\u534f\u8bae\u6682\u672a\u8bc6\u522b"
#define TXT_STAGE_UNKNOWN_HINT "\u5c1a\u672a\u5f00\u542f\u6d4b\u8bd5\uff0c\u53ef\u8fd4\u56de\u91cd\u8bd5"
#define TXT_FORGET_QUESTION "\u79fb\u9664\u8fd9\u53f0\u8bbe\u5907\u7684\u914d\u5bf9\u8bb0\u5f55\uff1f"
#define TXT_FORGET_HINT "\u4e0b\u6b21\u8fde\u63a5\u9700\u8981\u91cd\u65b0\u914d\u5bf9\u3002"
#define TXT_FORGET_ACTION "\u77ed\u6309\u786e\u5b9a\uff1a\u79fb\u9664\u914d\u5bf9"
#define TXT_FORGET_CANCEL "\u957f\u6309\u786e\u5b9a\uff1a\u4fdd\u7559\u914d\u5bf9\u5e76\u8fd4\u56de"
#define TXT_ERR_BLE "\u84dd\u7259\u521d\u59cb\u5316\u5931\u8d25\uff0c\u8bf7\u91cd\u542f"
#define TXT_ERR_DISPLAY "\u663e\u793a/LVGL \u521d\u59cb\u5316\u5931\u8d25\uff0c\u8bf7\u91cd\u542f"
#define TXT_ERR_BUTTON "\u6309\u952e\u521d\u59cb\u5316\u5931\u8d25\uff0c\u8bf7\u91cd\u542f"
#define TXT_ERR_MEMORY "\u5185\u5b58\u4e0d\u8db3\uff0c\u8bf7\u91cd\u542f"
#define TXT_ERR_CONNECT "\u8fde\u63a5\u5931\u8d25\uff0c\u8bf7\u91cd\u8bd5"
#define TXT_ERR_PASSKEY "\u9700\u8981\u5bc6\u7801\uff0c\u8bf7\u5207\u6362\u914d\u5bf9 + A \u6a21\u5f0f"
```

- [ ] **Step 2: Create `tools/generate_gamepad_fonts.py`**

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

- [ ] **Step 3: Generate fonts and verify coverage**

Run:

```bash
python3 tools/generate_gamepad_fonts.py
python3 tools/check_glyphs.py
```

Expected:

```text
Glyph coverage: PASS (... non-ASCII code point(s) covered by 3 font(s))
```

If a glyph is missing, add the string to the UI copy header, rerun the generator, and rerun the check.

- [ ] **Step 4: Compile the fonts into the main component**

In `main/CMakeLists.txt`, after `idf_component_register(...)`, add:

```cmake
target_sources(${COMPONENT_LIB} PRIVATE
    "${CMAKE_CURRENT_LIST_DIR}/../assets/fonts/gamepad_cjk_16.c"
    "${CMAKE_CURRENT_LIST_DIR}/../assets/fonts/gamepad_cjk_20.c"
    "${CMAKE_CURRENT_LIST_DIR}/../assets/fonts/gamepad_cjk_24.c"
)
```

- [ ] **Step 5: Add license files**

```bash
mkdir -p licenses
curl -fsSL https://raw.githubusercontent.com/1ikeMcFlurry/esp32c3-iine-gamepad/5838b54fdc49040a931f9fc5272318e0e497ea81/LICENSE -o licenses/LICENSE.esp32c3-iine-gamepad
curl -fsSL https://raw.githubusercontent.com/1ikeMcFlurry/esp32c3-iine-gamepad/5838b54fdc49040a931f9fc5272318e0e497ea81/licenses/OFL-NotoSansCJK.txt -o licenses/OFL-NotoSansCJK.txt
```

- [ ] **Step 6: Record the font asset in both asset READMEs**

Add a Fonts subsection entry to `assets/README.md` and its Chinese peer:

```markdown
| `fonts/gamepad_cjk_16.c`, `fonts/gamepad_cjk_20.c`, `fonts/gamepad_cjk_24.c` | LVGL 4bpp bitmap fonts, 16/20/24 px | Generated by `tools/generate_gamepad_fonts.py` from Noto Sans CJK SC (SIL OFL 1.1), source revision `f8d157532fbfaeda587e826d4cd5b21a49186f7c`, SHA-256 `2c76254f6fc379fddfce0a7e84fb5385bb135d3e399294f6eeb6680d0365b74b`. Contains printable ASCII plus the Chinese copy in `main/gamepad_text.h`. Integration: compiled by `main/CMakeLists.txt`. |
```

- [ ] **Step 7: Build firmware to prove the fonts compile**

Run:

```bash
idf.py build
```

Expected: `Project build complete.`

- [ ] **Step 8: Commit**

```bash
git add main/gamepad_text.h tools/generate_gamepad_fonts.py assets/fonts \
  assets/README.md assets/README.zh_CN.md licenses main/CMakeLists.txt
git commit -m "feat(gamepad): add Chinese copy and generated LVGL fonts"
```

---

### Task 5: Implement the new LVGL view

**Files:**
- Create: `main/gamepad_view.c`, `main/gamepad_view.h`
- Modify: `main/CMakeLists.txt`

**Interfaces:**
- Consumes: `gamepad_ui_t`, `TXT_*` macros, generated fonts.
- Produces: `void gamepad_view_init(void);`
- Produces: `void gamepad_view_update(const gamepad_ui_t *ui, int battery, uint32_t now_ms);`
- Produces: `void gamepad_view_show_error(const char *message);`

**Layout constants:**

| Element | Position/size |
| --- | --- |
| Screen | 240x320, background `0xF3F6FA` |
| Title | x=16, y=10, width 120, font `gamepad_cjk_20` |
| Badge | x=150, y=10, 52x24, radius 7, font `gamepad_cjk_16` |
| Battery | x=206, y=10, width 28, right-aligned, font `gamepad_cjk_16` |
| Footer line | y=280, x=16, width 208, 1 px `0xD1DCE9` |
| Footer label 1 | y=284, centered, font `gamepad_cjk_16` |
| Footer label 2 | y=302, centered, font `gamepad_cjk_16` |
| Empty labels | x=14, y=90 and y=106, width 212, centered |
| Device rows | x=14, y=122 + i*36, 212x32, radius 6 |
| Connecting steps | circle x=32, y=84 + i*40, 22x22; label x=56, y=84 + i*40 |
| Stick discs | centers (68,96) and (172,96), 64x64 |
| Shoulder row | x=16 + i*53, y=150, 50x24 |
| D-pad | up (50,178), down (50,226), left (24,202), right (76,202), 24x24 |
| Face buttons | A(206,206), B(180,230), X(180,180), Y(154,206), 26x26 circles |
| Small row | x=16 + i*53, y=258, 50x20 |
| Raw cells | x=15 + col*71, y=120 + row*20, 68x18 |
| Live graph container | x=0, y=62, 240x216 |
| Raw container | x=0, y=62, 240x216 |

- [ ] **Step 1: Create `main/gamepad_view.h`**

```c
#pragma once

#include "gamepad_ui.h"
#include <stdint.h>

void gamepad_view_init(void);
void gamepad_view_update(const gamepad_ui_t *ui, int battery, uint32_t now_ms);
void gamepad_view_show_error(const char *message);
```

- [ ] **Step 2: Create `main/gamepad_view.c`**

Implement the following structure. Keep every LVGL call inside `gamepad_view_init()` or `gamepad_view_update()`; callers hold `bsp_lvgl_lock()`.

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

For the page builders, create each page as `box(s_root, 0, 0, 240, 320, C_BG, 0)` and use the layout table above. Store the badge box/label for each page in `s_badge_box[PAGE_*]` and `s_badge_label[PAGE_*]` directly (do not use the placeholder index expression shown in the helper sketch; pass the page index into `header` instead).

- [ ] **Step 3: Implement `gamepad_view_init()`**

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

- [ ] **Step 4: Implement updates with these exact rules**

`gamepad_view_update()`:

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

`update_devices()`:
- Badge: red `TXT_BADGE_RETRY` when `ui->error[0]`; red `TXT_BADGE_UNSUPPORTED` when `strstr(ui->error, "no BLE HID")`; otherwise blue `TXT_BADGE_SCANNING`.
- Call `gamepad_ui_visible()` and render a four-row window: `rows = n + 2`, `first = selected >= 4 ? selected - 3 : 0`.
- For `row < n`, show a peer with `gamepad_ui_display_name()`, address, RSSI, and `TXT_LIST_SAVED`/`TXT_LIST_SELECTABLE`; selected uses blue background and white text.
- For `row == n`, show `TXT_LIST_REFRESH`.
- For `row == n + 1`, show `TXT_LIST_SHOW_ALL` or `TXT_LIST_ONLY_GAMEPAD` based on `ui->show_all`.
- Show `TXT_LIST_EMPTY` and `TXT_LIST_EMPTY2` when `n == 0`; hide them otherwise.
- Set the instruction hint to `TXT_ERR_PASSKEY` when `ui->error` contains `passkey`; otherwise set it to `TXT_ERR_CONNECT` when `ui->error[0]` is set.
- Row 0 is the top row at y=122; each row is 36 px tall.

`update_connecting()`:
- Set `s_conn_name` to the sanitized active peer name.
- `step = ui->link == GP_PAIRING ? 1 : ui->link == GP_DISCOVERING ? 2 : ui->link == GP_READY ? 3 : 0`.
- For each step, set circle background to `C_BLUE` when `i <= step`, else `C_LINE`; label text color to `C_WHITE` when `i <= step`, else `C_MUTED`.

`update_live()`:
- Badge: green `TXT_BADGE_CONNECTED` for non-vendor; for vendor use `TXT_BADGE_RECEIVING` when `protocol_stage == IINE_RECEIVING`, red `TXT_BADGE_ADAPTING` for `IINE_NO_INPUT`/`IINE_UNKNOWN`, blue `TXT_BADGE_CONNECTED` otherwise.
- `TXT_LIVE_COUNT` uses `ui->reports` and `ui->decoded ? TXT_LIVE_DECODED : TXT_LIVE_RAW`; when `ui->reports == 0`, use `TXT_LIVE_WAIT`.
- Toggle `s_graph` and `s_raw` by `ui->raw_view`; toggle `s_live_footer_graph`/`s_live_footer_raw`.
- Graph updates:
  - For each stick `side` in `{0,1}` use axes `0/1` and `3/4`, radius 24. Set the dot position to `(32 + dx - 6, 32 + dy - 6)`. Label with `TXT_AXIS_FORMAT` and `TXT_STICK_LEFT`/`TXT_STICK_RIGHT`; print `--` when the axis is absent.
  - D-pad: `pad = gamepad_ui_dpad(ui)`; update each of the four boxes with `button_color()` and `down ? C_WHITE : C_INK`.
  - Face (indices 0..3), shoulders (4..7), small (8..11): update each box/circle using `button_color(ui->input.buttons & (1u << i), ui->button_pressed_ms[i], now)`.
- Raw updates:
  - Summary lines: `TXT_RAW_RECEIVED` with `(unsigned long)ui->packets` and `(unsigned long)ui->bad_packets`; `TXT_RAW_CHANGED` with `ui->reports` and `ui->raw_length`; `TXT_RAW_REPORT` with `ui->report_id` and `ui->raw_length`.
  - For i in 0..14: present when `i < ui->raw_length`; changed when present and `ui->changed_ms[i] && now - ui->changed_ms[i] < 700`; cell background `C_BLUE` when changed, else `C_WHITE`; text white when changed, ink when present, muted when absent.
  - Stage card: if `!ui->vendor`, use `TXT_RAW_UNKNOWN_TITLE`/`TXT_RAW_UNKNOWN_HINT` when `ui->reports && !ui->decoded`, otherwise `TXT_RAW_TITLE`/`TXT_FOOTER_RAW_HINT`. Otherwise map `IINE_CAPABILITIES`, `IINE_STARTING`, `IINE_WAITING`, `IINE_RECEIVING`, `IINE_NO_INPUT`, `IINE_UNKNOWN` to the matching `TXT_STAGE_*` title/hint pairs. If `ui->decoded` is true, use `TXT_STAGE_RECEIVING` and `TXT_STAGE_CHANGED`.

`update_forget()`: set `s_forget_name` from the sanitized `ui->active.name`.

`gamepad_view_show_error()`:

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

- [ ] **Step 5: Add the view source to `main/CMakeLists.txt`**

Add `"gamepad_view.c"` to `SRCS`.

- [ ] **Step 6: Build firmware and fix compile errors**

Run:

```bash
idf.py build
```

Expected: `Project build complete.`

- [ ] **Step 7: Commit**

```bash
git add main/gamepad_view.c main/gamepad_view.h main/CMakeLists.txt
git commit -m "feat(gamepad): add LVGL Chinese gamepad interface"
```

---

### Task 6: Wire the dedicated application and remove demo sources

**Files:**
- Modify: `main/main.c`
- Modify: `main/CMakeLists.txt`

**Interfaces:**
- Consumes: `gamepad_hid_start()`, `gamepad_hid_command()`, `gamepad_ui_*`, `gamepad_view_*`, `bsp_*`.
- Produces: the final firmware entry point.

- [ ] **Step 1: Replace `main/main.c` with this application**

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

- [ ] **Step 2: Remove the old demo sources from `main/CMakeLists.txt`**

The `SRCS` list must become:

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

Keep the `target_sources` block for the three fonts. Do not delete the old `demo_*.c` files.

- [ ] **Step 3: Build firmware**

Run:

```bash
idf.py build
```

Expected: `Project build complete.` Investigate any unresolved symbols, stack warnings, or missing NimBLE features before proceeding.

- [ ] **Step 4: Run the static gate**

Run:

```bash
./tools/validate.sh --static
```

Expected: `Host tests: PASS` and `Glyph coverage: PASS`. Fix compile or coverage failures before committing.

- [ ] **Step 5: Commit**

```bash
git add main/main.c main/CMakeLists.txt
git commit -m "feat(gamepad): boot directly into the gamepad application"
```

---

### Task 7: Run the complete gate and hand off device testing

**Files:**
- No planned source changes. Fix regressions found by the gate.

- [ ] **Step 1: Run the complete repository gate**

Run:

```bash
./tools/validate.sh
```

Expected:

```text
Host tests: PASS
Firmware build: PASS
```

- [ ] **Step 2: Inspect firmware size and heap budget**

Run:

```bash
idf.py size-components
idf.py size-files
```

Record the app size, font sizes, and the largest components. Confirm the factory partition still fits and internal RAM headroom is reasonable for NimBLE + LVGL.

- [ ] **Step 3: Ask for device testing before claiming completion**

Report the automated results first:

```text
Build: PASS
Host tests: PASS
Device tests: NOT RUN
Unverified: L1241 scan/pair/input, Chinese rendering, bond persistence, HID fallback
```

Then ask the user for explicit approval to flash and test the device. Use the [on-device testing handoff](../../development/ai-guide.md#offer-on-device-testing). Do not claim `Device tests: PASS` without the device matrix.

- [ ] **Step 4: If device testing is approved, run this matrix**

1. Boot into the device list; battery percentage renders or is absent when unavailable.
2. L1241 in Pairing + A mode appears as `IINE GAMEPAD`; connect completes the four steps.
3. Both sticks, D-pad, A/B/X/Y, L/R/ZL/ZR, -/+/L3/R3 respond; releases clear; short presses show the pale cue.
4. Short OK toggles graph/raw; changed bytes highlight; counters update.
5. Long OK disconnects and returns to the list; rescan works.
6. Restart, select the saved device, and confirm the bond restores without re-pairing.
7. Long OK on a saved device opens unpair confirmation; confirming requires re-pairing.
8. Unknown identity or broken HID mapping shows raw diagnostics only.
9. Every Chinese page renders without missing-glyph boxes; no watchdog reset or memory exhaustion after several minutes.
10. If a standard BLE HID gamepad is available, verify the HID path; otherwise keep it in `Unverified`.

- [ ] **Step 5: Commit any gate or device fixes**

```bash
git add <changed files>
git commit -m "fix(gamepad): resolve validation and device-test findings"
```

---

## Self-Review

- Spec coverage: dedicated application, L1241 private + HID fallback, scan/connect, live view, raw diagnostics, persistence, manual reconnect, Chinese UI, no USB bridge, BSP unchanged, tests, licenses, device handoff. All are mapped to Tasks 1-7.
- Placeholder scan: no `TBD`, `TODO`, or "add error handling" steps. The LVGL view task gives exact layout constants, API, and update rules; repetitive widget creation is left as concrete helper calls rather than omitted behavior.
- Type consistency: `gamepad_hid_start` returns `esp_err_t`; `gamepad_ui_key` returns `ui_action_t` with an embedded `peer`; `gamepad_hid_command` takes `const gamepad_peer_t *`; the view consumes `gamepad_ui_t` and the `TXT_*` macros. The English plan uses `\uXXXX` escapes; the Chinese plan carries the same copy in readable form.
