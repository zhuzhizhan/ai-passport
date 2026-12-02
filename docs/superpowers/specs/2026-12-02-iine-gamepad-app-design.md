<p align="right">
  <a href="2026-12-02-iine-gamepad-app-design.zh_CN.md">简体中文</a> · <strong>English</strong>
</p>

# IINE L1241 Gamepad Application Design

- Date: 2026-12-02
- Status: approved design, ready for implementation planning
- Reference: [1ikeMcFlurry/esp32c3-iine-gamepad](https://github.com/1ikeMcFlurry/esp32c3-iine-gamepad) (MIT), branch `codex/main`
- UI copy note: this English document describes labels in English; the exact Simplified Chinese strings live in the linked `zh_CN` document and must match the generated font inventory.

## 1. Summary

Turn this repository's firmware into a dedicated gamepad application for the FoloToy AI Passport hardware. The device becomes a BLE central that scans for, pairs with, and displays input from an IINE L1241 controller over its measured private BLE channel, with a generic BLE HID fallback. The application uses a new Chinese LVGL interface and does not reuse the existing hardware-test menu shell.

## 2. Context

The current firmware is the baseline BSP hardware-test demo built around a three-button, 240x320 ST7789 badge. The reference repository proves a working L1241 path:

- private IINE configuration service `d7f010e0-...` with write/notify characteristics;
- identity `07 10 02 20 27 02` selects the measured L1241 input layout;
- handshake: subscribe, identity query, capability query, enter test mode, open the button-test page, keep it alive, decode `0x1F` incremental records;
- standard BLE HID service `0x1812` support exists as an unverified fallback.

The reference implementation draws directly to the LCD and owns its own display/ADC drivers. This project keeps its BSP drivers and rebuilds the presentation with LVGL.

## 3. Decisions

| Topic | Decision |
| --- | --- |
| Application form | Replace the runtime with a gamepad-dedicated application; keep `demo_*.c` files but stop compiling them. |
| Controller scope | IINE L1241 private protocol first, plus generic BLE HID parsing. |
| Features | Scan/select/pair/connect, live input visualization, raw-data diagnostics, bond persistence and manual reconnect. |
| USB bridge | Not implemented: ESP32-C3 has USB Serial/JTAG only, with no USB OTG, so native USB HID gamepad enumeration is unavailable. |
| Reconnect | No automatic connection. Saved devices appear in the list and require a user key press. |
| UI language | Simplified Chinese with a bundled Noto Sans CJK SC subset. |
| Visual style | Light blue/white dashboard, redesigned pages and controls. |
| Porting route | Port the reference BLE/protocol/decoder modules and pure UI state machine; write a new LVGL view layer. |
| BSP boundary | No BSP public API, pin, or partition changes. |

## 4. Architecture and file layout

```text
main/
  main.c                    boot, BSP init, NimBLE host, app task
  gamepad_hid.c/.h          ported BLE central, scan/connect/GATT/bonding
  iine_link.c/.h            ported IINE private handshake and keepalive
  iine_protocol.c/.h        ported frame codec and input-record decoder
  hid_input.c/.h            ported standard HID descriptor parser/decoder
  gamepad_ui.c/.h           pure application state machine
  gamepad_view.c/.h         new LVGL Chinese pages and widget updates
assets/fonts/
  gamepad_cjk_16.c          generated LVGL CJK subset
  gamepad_cjk_20.c
  gamepad_cjk_24.c
licenses/
  LICENSE.esp32c3-iine-gamepad
  OFL-NotoSansCJK.txt
```

`main/CMakeLists.txt` compiles only the new application sources and fonts. Existing `demo_*.c`, `ui_pixel*.c`, and `demo_navigation.c` remain in the repository as reference material but are not part of the firmware.

The BSP continues to own display, buttons, battery, and I2C. No changes to `components/bsp` are expected.

## 5. Threading and data flow

```text
NimBLE host task --gamepad_event_t--> event queue (depth 32)
BSP button callback --key event-----> key queue
                                        |
                              app task (sole owner of gamepad_ui)
                                        |
                               bsp_lvgl_lock()
                                        v
                              gamepad_view widget updates
```

- The BLE callback copies an event into the FreeRTOS queue and returns. It never touches LVGL and never blocks.
- The app task waits on the queues with a 50 ms timeout so time-based effects refresh even when no event arrives.
- All LVGL access happens under `bsp_lvgl_lock()`; no LVGL call is made from the BLE host task or the button callback.
- The NimBLE host is initialized once at boot and stays alive. Link failures are recovered by the reference retry logic. Host initialization failure shows a Chinese error page and requires a restart.
- `gamepad_hid_command()` remains the only app-to-BLE entry point and uses a bounded command queue.

## 6. UI design

The screen is 240x320 with a 30 px rounded-corner mask. Content keeps at least a 16 px margin and avoids the corners. The battery percentage is drawn at the top right; a reading of `-1` draws no number.

### 6.1 Pages

1. **Device list**
   - Title "IINE Gamepad"; status badge "Scanning", "Retry", or "Unsupported".
   - Instruction card: hold Pairing + A for about 3 seconds, then select `IINE GAMEPAD`.
   - Up to four device rows with name, short address, RSSI, and "Paired"; selected row is blue.
   - Fixed rows for "Refresh device list" and "Show all Bluetooth devices / Gamepads only".
   - Footer hints for selection and long-press unpair.
2. **Connecting**
   - Title "Connect Gamepad"; badge "Pairing"; active device name.
   - Four steps: connect BLE, pair/encrypt, read input service, enter live view.
   - Footer: keep the controller in pairing mode; long-press OK cancels.
3. **Live input, graphic view**
   - Left and right stick discs, D-pad, A/B/X/Y diamond, L/R/ZL/ZR, and a bottom strip with -/+/L3/R3.
   - Held controls are blue; a control released within about 600 ms keeps a pale-blue cue.
   - Axis/coordinate values are secondary text.
4. **Live input, raw-data view**
   - Same page toggled by a short OK press.
   - Shows received count, CRC/bad-frame count, report ID, and length.
   - Fifteen bytes in a three-column grid; changed bytes highlight.
   - Shows the IINE handshake stage and an explicit "Unrecognized" state when the layout is unknown.
5. **Unpair confirmation**
   - Device name and explanation.
   - Red action "Short OK: remove pairing".
   - Footer "Long OK: keep pairing and return".

### 6.2 Navigation

- List: Up/Down selects; short OK connects, refreshes, or toggles the filter; long OK on a saved peer opens unpair confirmation.
- Connecting: long OK cancels and returns to the list.
- Live: short OK toggles graphic/raw view; long OK disconnects and returns to the list.
- Unpair: short OK removes the pairing; long OK returns without changes.

Only single-key actions are used, matching the shared-ADC three-button hardware.

### 6.3 Fonts

- Generate LVGL bitmap fonts from Noto Sans CJK SC at 16, 20, and 24 px, containing only the application's Chinese text plus printable ASCII.
- Store generated sources in `assets/fonts/`; compile them through `main/CMakeLists.txt`.
- The font must expose `lv_font_t` definitions with `lv_font_fmt_txt_cmap_t` tables so `tools/check_glyphs.py` verifies coverage.
- Every Chinese label explicitly selects its font at creation; theme defaults are not relied on.
- Runtime device names are filtered to printable ASCII before display, with unsupported characters replaced by `?`. Raw names are logged only.

## 7. BLE lifecycle and protocol behavior

### 7.1 Configuration

`sdkconfig.defaults` changes:

```text
CONFIG_BT_NIMBLE_ROLE_CENTRAL=y
CONFIG_BT_NIMBLE_ROLE_OBSERVER=y
CONFIG_BT_NIMBLE_ROLE_PERIPHERAL=y     # keeps GAP/GATT services compilable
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
CONFIG_BT_CTRL_BLE_MAX_ACT=2
```

### 7.2 Startup

1. Initialize BSP display, LVGL, I2C, and battery.
2. Initialize NVS without automatic erase.
3. Initialize NimBLE once; register GAP/GATT services; configure security (`NO_IO`, bonding, SC, no MITM, encryption/identity keys); initialize the bond store.
4. Create the app event queues and task; create the LVGL application.
5. On sync, infer the BLE address and start scanning. No device is connected automatically.

### 7.3 Scan and connect

- Scan for 10 seconds with active scanning, because names often appear only in scan responses.
- Deduplicate by address, keep 16 candidates, and treat a peer as a gamepad candidate when its name contains `gamepad`, `controller`, or `iine`, or when its advertisement includes HID service `0x1812`.
- The user selects a peer with the keys. The app queues `GP_CMD_CONNECT`.
- On connection, initiate security, wait for an encrypted link, then exchange MTU and discover services.

### 7.4 Protocol selection

1. If HID service `0x1812` exists, read the Report Map, parse descriptors, enable Report Protocol when needed, and subscribe to all Input Report characteristics (`0x2a4d`).
2. Otherwise, if the IINE private service exists, run the bounded private handshake: identity query `0x91`, capability query `0xB0/00 01`, enter test mode `0x1D/02 DF AB`, open the button-test page `0x1D/05 DF AB 00 06 05`, and one-second keepalives.
3. If neither exists, keep the connection and show raw diagnostic data only.
4. The L1241 input layout is enabled only when the 8-byte identity matches `07 10 02 20 27 02`. Other identities remain in raw diagnostics.

### 7.5 Persistence

- Store the last successfully bonded and discovered peer in NVS namespace `iine_app`, key `last_peer`.
- NimBLE owns bonding keys through its bond store.
- Never erase NVS automatically on initialization failure.
- Saved peers appear in the list after sync. The user must still select them.
- Unpair removes both the NimBLE peer and the `last_peer` record while preserving all other NVS data.

## 8. Error handling

| Condition | Behavior |
| --- | --- |
| NVS or NimBLE host initialization failure | Chinese error page; log the cause; require restart; no automatic erase. |
| Scan completion with no selection | Rescan after 2 seconds; keep saved peers. |
| Connect, security, or discovery timeout (45 s) | Terminate, clear input, show error, rescan after 2 seconds. |
| Peer requires a passkey | Show "Passkey required; switch to Pairing + A mode"; do not open an input dialog. |
| Bond missing / repeat pairing | Delete stale peer keys and request re-pairing. |
| Unknown IINE identity or unsupported HID map | Stay connected; show raw bytes and counters; do not claim compatibility. |
| Disconnect | Clear input and press cues, return to the list, rescan. |
| Command queue full | Show a retry message; never block the BLE host. |
| Input event queue full | Drop and count the event; log a warning. |
| Report longer than 64 bytes | Ignore the report and log its length. |
| No IINE input for 12 seconds after entering test mode | Show "Connected, no input yet". |

## 9. Out of scope

- USB HID gamepad bridging.
- Rumble, gyroscope, macros, remapping, firmware update, and calibration writes.
- Audio, Wi-Fi, and low-power/deep-sleep application pages.
- Automatic reconnection to nearby or saved devices.
- Changes to `components/bsp`, pin assignments, or the partition table.

## 10. Testing and validation

### 10.1 Host tests

Add to `./tools/validate.sh --static`:

- `test_iine_protocol.c`: frame build/parse, CRC, serial/nonce, request whitelist, incremental decode.
- `test_hid_input.c`: descriptor parsing, report IDs, buttons/axes/hat, malformed and truncated input.
- `test_gamepad_ui.c`: list selection, saved peers, page transitions, disconnect/unpair, raw-view toggle.
- Replay the reference `l1241_fw2702_input.txt` fixture to cover twelve buttons, D-pad, stick extremes, combinations, and releases.
- Add regressions for "invalid frame does not partially update state", "serial/nonce changes are not treated as input", and "device names are ASCII-filtered".

Chinese glyph coverage is checked automatically by `tools/check_glyphs.py`.

### 10.2 Build and firmware gate

- `./tools/validate.sh --static`: repository checks, host tests, glyph coverage.
- `./tools/validate.sh --firmware`: ESP-IDF 5.5.3 build and merged-image verification.
- `./tools/validate.sh`: complete gate.
- Output remains `build/FoloToy-AI-Passport-full.bin`; partition table unchanged; `docs/CHANGELOG*` not edited.

### 10.3 Device test matrix

1. Boot directly into the device list; battery percentage renders correctly, and an unavailable reading draws no number.
2. Put the L1241 in Pairing + A mode for about 3 seconds; scan finds `IINE GAMEPAD`; connect completes the four steps.
3. Verify both sticks, D-pad, A/B/X/Y, L/R/ZL/ZR, −/＋, and L3/R3; releases clear immediately and short presses show the pale cue.
4. Short OK toggles graphic/raw view; changed bytes highlight; counters behave sensibly.
5. Long OK disconnects and returns to the list; scanning can reconnect.
6. After a restart, the saved device remains listed; selecting it restores the bond without re-pairing.
7. Long OK on a saved device opens unpair confirmation; confirming requires pairing next time.
8. Unknown IINE identity or a broken HID map shows raw diagnostics without claiming support.
9. Every Chinese page renders without missing-glyph boxes; rounded corners, backlight, and layout are intact; several minutes of input cause no watchdog reset or memory exhaustion.
10. If a standard BLE HID gamepad is available, verify the HID path; otherwise report it as unverified.

### 10.4 Delivery report

```text
Build: PASS / FAIL / NOT RUN
Host tests: PASS / FAIL / NOT RUN
Device tests: PASS / FAIL / NOT RUN
Unverified: remaining board, instrument, or user checks
```

## 11. Licensing and attribution

- Ported source files carry a header noting the reference repository and its MIT license.
- Keep the reference MIT license text under `licenses/LICENSE.esp32c3-iine-gamepad`.
- Record the Noto Sans CJK SC OFL license, generation command, character inventory, and destination in `assets/README.md`; keep the OFL text under `licenses/OFL-NotoSansCJK.txt`.
- Do not copy the reference's custom LCD renderer or its font bitmap; only port protocol, BLE, decoder, state-machine, and test logic, and write a new LVGL view.

## 12. Acceptance criteria

- The firmware boots into the new Chinese gamepad UI, not the old test menu.
- The L1241 private path connects, reports live input, and persists a bond across restart.
- Raw diagnostics remain available for unknown identities or failed mapping.
- The static gate, firmware build, and host tests pass.
- Device verification is reported separately and honestly, including any unverified HID path.

## 13. Risks

- **Memory pressure:** NimBLE central + GATT client + bonding + LVGL + CJK fonts on a no-PSRAM ESP32-C3. Mitigate with a single LVGL buffer (already configured), small event queues, and measured heap checks.
- **L1241 protocol drift:** Only firmware `27.02` is measured. Unknown identities stay in raw mode.
- **HID path unverified:** Generic BLE HID support is ported but must be device-tested separately.
- **Font coverage:** Dynamic device names are not part of the static font; the ASCII-filter contract prevents missing glyphs.
- **Long-press semantics:** The BSP long-press threshold is 500 ms, shorter than the reference's 900 ms. Confirm it feels correct on device.

## 14. Open questions

None blocking implementation. Device verification will resolve the long-press feel and the optional HID path.
