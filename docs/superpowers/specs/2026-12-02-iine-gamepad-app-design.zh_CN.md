<p align="right">
  <strong>简体中文</strong> · <a href="2026-12-02-iine-gamepad-app-design.md">English</a>
</p>

# 良值 L1241 手柄应用设计

- 日期：2026-12-02
- 状态：设计已确认，可进入实现计划
- 参考：[1ikeMcFlurry/esp32c3-iine-gamepad](https://github.com/1ikeMcFlurry/esp32c3-iine-gamepad)（MIT），分支 `codex/main`

## 1. 概述

把本仓库固件改造成 FoloToy AI Passport 硬件上的手柄专用应用。设备作为 BLE 主机扫描、配对并显示良值 L1241 手柄的输入，优先走已实测的私有 BLE 通道，同时保留通用 BLE HID 解析作为回退。应用使用全新的中文 LVGL 界面，不复用现有硬件测试菜单外壳。

## 2. 背景

当前固件是基于三键、240x320 ST7789 工牌的 BSP 硬件测试示例。参考仓库已验证 L1241 路径：

- 私有 IINE 配置服务 `d7f010e0-...`，包含 write/notify 特征；
- 身份 `07 10 02 20 27 02` 启用已实测的 L1241 输入布局；
- 握手：订阅、身份查询、能力查询、进入测试模式、打开按键测试页、定时维持、解码 `0x1F` 增量记录；
- 标准 BLE HID 服务 `0x1812` 解析作为未实测回退。

参考实现直接绘制 LCD，并自带显示/ADC 驱动。本项目保留 BSP 驱动，用 LVGL 重建界面。

## 3. 决策

| 主题 | 决策 |
| --- | --- |
| 应用形态 | 运行时替换为手柄专用应用；保留 `demo_*.c` 源文件但不再编译。 |
| 手柄范围 | 优先支持良值 L1241 私有协议，同时支持通用 BLE HID 解析。 |
| 功能 | 扫描/选择/配对/连接、实时输入可视化、原始数据诊断、绑定持久化与手动重连。 |
| USB 桥接 | 不实现：ESP32-C3 只有 USB Serial/JTAG，没有 USB OTG，无法原生枚举 USB HID 手柄。 |
| 重连 | 不自动连接。已保存设备出现在列表中，必须由用户按键选择。 |
| 界面语言 | 简体中文，内置 Noto Sans CJK SC 子集。 |
| 视觉风格 | 浅蓝白仪表盘，重新设计页面与控件。 |
| 移植路线 | 移植参考仓库的 BLE/协议/解码模块和纯 UI 状态机；重写 LVGL 视图层。 |
| BSP 边界 | 不改 BSP 公共 API、引脚或分区表。 |

## 4. 架构与文件组织

```text
main/
  main.c                    启动、BSP 初始化、NimBLE host、应用任务
  gamepad_hid.c/.h          移植的 BLE 主机：扫描/连接/GATT/绑定
  iine_link.c/.h            移植的 IINE 私有握手与维持
  iine_protocol.c/.h        移植的帧编解码与输入记录解码
  hid_input.c/.h            移植的标准 HID 描述符解析/解码
  gamepad_ui.c/.h           纯应用状态机
  gamepad_view.c/.h         全新的 LVGL 中文页面与控件更新
assets/fonts/
  gamepad_cjk_16.c          生成的 LVGL 中文子集
  gamepad_cjk_20.c
  gamepad_cjk_24.c
licenses/
  LICENSE.esp32c3-iine-gamepad
  OFL-NotoSansCJK.txt
```

`main/CMakeLists.txt` 只编译新应用源文件与字体。现有 `demo_*.c`、`ui_pixel*.c`、`demo_navigation.c` 保留在仓库作为参考，但不参与固件。

BSP 继续负责显示、按键、电池与 I2C。预计不改 `components/bsp`。

## 5. 线程模型与数据流

```text
NimBLE host task --gamepad_event_t--> 事件队列（深度 32）
BSP 按键回调 ----key event----------> 按键队列
                                        |
                              应用任务（唯一拥有 gamepad_ui）
                                        |
                               bsp_lvgl_lock()
                                        v
                              gamepad_view 控件更新
```

- BLE 回调只把事件拷入 FreeRTOS 队列后返回，绝不访问 LVGL，绝不阻塞。
- 应用任务以 50ms 超时等待队列，保证没有事件时也能刷新时间类效果。
- 所有 LVGL 访问都在 `bsp_lvgl_lock()` 内；BLE host 任务和按键回调不做 LVGL 调用。
- NimBLE host 启动时初始化一次并常驻。链路失败由参考重试逻辑恢复；host 初始化失败显示中文错误页并要求重启。
- `gamepad_hid_command()` 仍是应用发起 BLE 操作的唯一入口，使用有界命令队列。

## 6. 界面设计

屏幕 240x320，带 30px 圆角遮罩。内容至少留 16px 边距并避开四角。右上角显示电池百分比；读数为 `-1` 时不画数字。

### 6.1 页面

1. **设备列表**
   - 标题“良值手柄”；状态徽标“搜索中”“重试”或“不支持”。
   - 提示卡：长按配对键 + A 约 3 秒，然后选择 `IINE GAMEPAD`。
   - 最多四行设备，显示名称、短地址、RSSI、“已配对”；选中行蓝底。
   - 固定行“刷新设备列表”和“查看所有蓝牙设备/只看手柄”。
   - 底部提示选择与长按取消配对操作。
2. **连接中**
   - 标题“连接手柄”；徽标“配对中”；当前设备名。
   - 四步进度：连接蓝牙、配对并加密、读取输入服务、进入实时界面。
   - 底部提示保持配对模式；长按确定取消。
3. **实时输入图形页**
   - 左右摇杆圆盘、十字键、A/B/X/Y 菱形、L/R/ZL/ZR，底部 −/＋/L3/R3。
   - 按住为蓝色；约 600ms 内松开保留浅蓝提示。
   - 轴值/坐标作为次要文字。
4. **实时输入原始数据页**
   - 同一页短按确定切换。
   - 显示接收数、校验失败数、Report ID 和长度。
   - 15 字节按三列网格显示；变化字节高亮。
   - 显示 IINE 握手阶段；布局未知时明确显示“未识别”。
5. **取消配对确认**
   - 设备名与说明。
   - 红色操作“短按确定：移除配对”。
   - 底部“长按确定：保留配对并返回”。

### 6.2 导航

- 列表：上/下选择；短按确定连接、刷新或切换筛选；已配对设备长按确定进入取消配对。
- 连接中：长按确定取消并返回列表。
- 实时页：短按确定切换图形/原始数据；长按确定断开并返回列表。
- 取消配对：短按确定移除；长按确定返回且不修改。

只使用单键操作，匹配共用一个 ADC 的三键硬件。

### 6.3 字体

- 用 Noto Sans CJK SC 生成 16、20、24px 的 LVGL 点阵字体，仅包含应用中文文案与可打印 ASCII。
- 生成源码放在 `assets/fonts/`，通过 `main/CMakeLists.txt` 编译。
- 字体必须提供带 `lv_font_fmt_txt_cmap_t` 表的 `lv_font_t` 定义，让 `tools/check_glyphs.py` 校验覆盖。
- 每个中文标签创建时显式选择字体，不依赖主题默认字体。
- 运行期设备名显示前过滤为可打印 ASCII，无法显示的字符替换为 `?`；原始名称只写日志。

## 7. BLE 生命周期与协议行为

### 7.1 配置

`sdkconfig.defaults` 变更：

```text
CONFIG_BT_NIMBLE_ROLE_CENTRAL=y
CONFIG_BT_NIMBLE_ROLE_OBSERVER=y
CONFIG_BT_NIMBLE_ROLE_PERIPHERAL=y     # 保持 GAP/GATT 服务可编译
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

### 7.2 启动

1. 初始化 BSP 显示、LVGL、I2C 与电池。
2. 初始化 NVS，不自动擦除。
3. 初始化一次 NimBLE；注册 GAP/GATT 服务；配置安全（`NO_IO`、绑定、SC、非 MITM、加密/身份密钥）；初始化绑定存储。
4. 创建应用事件队列与任务；创建 LVGL 应用。
5. sync 后推断 BLE 地址并开始扫描。不自动连接任何设备。

### 7.3 扫描与连接

- 主动扫描 10 秒，因为名称常只出现在 scan response。
- 按地址去重，保留 16 个候选；名称包含 `gamepad`、`controller` 或 `iine`，或广播含 HID 服务 `0x1812` 的设备标为手柄候选。
- 用户用按键选择设备，应用入队 `GP_CMD_CONNECT`。
- 连接后发起安全流程，等待加密链路，再交换 MTU 并发现服务。

### 7.4 协议选择

1. 存在 HID 服务 `0x1812` 时，读取 Report Map、解析描述符、必要时启用 Report Protocol，并订阅所有 Input Report 特征（`0x2a4d`）。
2. 否则若存在 IINE 私有服务，执行有界私有握手：身份查询 `0x91`、能力查询 `0xB0/00 01`、进入测试模式 `0x1D/02 DF AB`、打开按键测试页 `0x1D/05 DF AB 00 06 05`，并每秒维持。
3. 两者都不存在时保持连接，只显示原始诊断数据。
4. 仅当 8 字节身份匹配 `07 10 02 20 27 02` 时启用 L1241 输入布局；其他身份保留原始诊断。

### 7.5 持久化

- 把最近一次成功绑定并完成发现的设备保存到 NVS 命名空间 `iine_app`，键 `last_peer`。
- NimBLE 通过自身绑定存储保存密钥。
- 初始化失败绝不自动擦除 NVS。
- sync 后已保存设备出现在列表中，但仍需用户选择。
- 取消配对同时删除 NimBLE peer 与 `last_peer`，保留其他 NVS 数据。

## 8. 错误处理

| 条件 | 行为 |
| --- | --- |
| NVS 或 NimBLE host 初始化失败 | 中文错误页；记录原因；要求重启；不自动擦除。 |
| 扫描结束仍无选择 | 2 秒后重新扫描；保留已保存设备。 |
| 连接、安全或发现超时（45 秒） | 断开、清空输入、显示错误、2 秒后重新扫描。 |
| 手柄要求 passkey | 显示“需要密码，请切换配对 + A 模式”；不弹输入框。 |
| 绑定丢失/重复配对 | 删除过期密钥并要求重新配对。 |
| 未知 IINE 身份或不支持的 HID 映射 | 保持连接；显示原始字节与计数；不声称兼容。 |
| 断线 | 清空输入与按下提示，回到列表并重新扫描。 |
| 命令队列满 | 显示重试提示；不阻塞 BLE host。 |
| 输入事件队列满 | 丢弃并计数；串口告警。 |
| 报告超过 64 字节 | 忽略该报告并记录长度。 |
| 进入测试模式后 12 秒无 IINE 输入 | 显示“已连接，尚无输入”。 |

## 9. 不在本次范围

- USB HID 手柄桥接。
- 震动、陀螺仪、宏、按键重映射、固件升级和校准写入。
- 音频、Wi-Fi、低功耗/深度睡眠应用页面。
- 自动连接附近或已保存设备。
- 修改 `components/bsp`、引脚或分区表。

## 10. 测试与验证

### 10.1 主机测试

加入 `./tools/validate.sh --static`：

- `test_iine_protocol.c`：帧构建/解析、CRC、序号/nonce、请求白名单、增量解码。
- `test_hid_input.c`：描述符解析、Report ID、按钮/轴/hat、异常与截断输入。
- `test_gamepad_ui.c`：列表选择、已保存设备、页面切换、断开/取消配对、原始页切换。
- 回放参考仓库 `l1241_fw2702_input.txt` 样本，覆盖 12 按键、十字键、摇杆端点、组合与释放。
- 增加“无效帧不部分更新状态”“序号/nonce 变化不当作输入”“设备名 ASCII 过滤”回归用例。

中文覆盖由 `tools/check_glyphs.py` 自动检查。

### 10.2 构建与固件门禁

- `./tools/validate.sh --static`：仓库检查、主机测试、字形覆盖。
- `./tools/validate.sh --firmware`：ESP-IDF 5.5.3 构建与 merged-image 校验。
- `./tools/validate.sh`：完整门禁。
- 输出仍为 `build/FoloToy-AI-Passport-full.bin`；分区表不变；不编辑 `docs/CHANGELOG*`。

### 10.3 真机测试矩阵

1. 上电直接进入设备列表；电池百分比正常，读数不可用时不画数字。
2. L1241 进入配对 + A 模式约 3 秒；扫描到 `IINE GAMEPAD`；连接完成四步握手。
3. 验证双摇杆、十字键、A/B/X/Y、L/R/ZL/ZR、−/＋、L3/R3；释放立即清除，短按有浅蓝提示。
4. 短按确定切换图形/原始数据页；变化字节高亮；计数行为合理。
5. 长按确定断开并回列表；再次扫描可重连。
6. 重启后已保存设备仍在列表；选择后恢复绑定，无需重新配对。
7. 已保存设备长按确定进入取消配对；确认后下次需要重新配对。
8. 未知 IINE 身份或 HID 映射失败时只显示原始诊断，不声称支持。
9. 所有中文页面无缺字方框；圆角、背光与布局正常；连续输入数分钟无看门狗复位或内存耗尽。
10. 若有标准 BLE HID 手柄，验证 HID 路径；否则报告为未验证。

### 10.4 交付报告

```text
Build: PASS / FAIL / NOT RUN
Host tests: PASS / FAIL / NOT RUN
Device tests: PASS / FAIL / NOT RUN
Unverified: 剩余板卡、仪器或用户检查
```

## 11. 许可与归属

- 移植源文件头注明参考仓库及其 MIT 许可。
- 在 `licenses/LICENSE.esp32c3-iine-gamepad` 保留参考 MIT 许可文本。
- 在 `assets/README.md` 记录 Noto Sans CJK SC 的 OFL 许可、生成命令、字符清单与目标位置；OFL 文本放在 `licenses/OFL-NotoSansCJK.txt`。
- 不复制参考仓库的自定义 LCD 渲染器和字体位图；只移植协议、BLE、解码、状态机与测试逻辑，并重写 LVGL 视图。

## 12. 验收标准

- 固件启动进入新的中文手柄界面，而不是旧测试菜单。
- L1241 私有路径可连接、实时显示输入，并在重启后保留绑定。
- 未知身份或映射失败时仍可使用原始诊断。
- 静态门禁、固件构建与主机测试通过。
- 真机验证单独、如实报告，包括未验证的 HID 路径。

## 13. 风险

- **内存压力：** 无 PSRAM 的 ESP32-C3 上同时运行 NimBLE 主机 + GATT client + 绑定 + LVGL + 中文字体。用现有单 LVGL 缓冲、小事件队列和实测堆余量缓解。
- **L1241 协议漂移：** 只实测固件 `27.02`；未知身份保留原始模式。
- **HID 路径未实测：** 通用 BLE HID 支持已移植，但需单独做真机验证。
- **字体覆盖：** 动态设备名不在静态字体范围内；ASCII 过滤约定避免缺字。
- **长按手感：** BSP 长按阈值为 500ms，比参考的 900ms 短；需在真机确认。

## 14. 待定问题

没有阻塞实现的问题。真机验证将确认长按手感和可选的 HID 路径。
