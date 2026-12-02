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

static lv_obj_t *s_rows[4], *s_row_name[4], *s_row_detail[4];
static lv_obj_t *s_list_hint2;
static lv_obj_t *s_conn_name, *s_step_circle[4], *s_step_label[4];
static lv_obj_t *s_live_count, *s_graph, *s_raw;
static lv_obj_t *s_stick_dot[2], *s_stick_label[2];
static lv_obj_t *s_dpad[4], *s_dpad_label[4];
static lv_obj_t *s_face[4], *s_face_label[4];
static lv_obj_t *s_shoulder[4], *s_shoulder_label[4];
static lv_obj_t *s_small[4], *s_small_label[4];
static lv_obj_t *s_raw_summary[2], *s_raw_report;
static lv_obj_t *s_raw_cell[15], *s_raw_text[15];
static lv_obj_t *s_raw_title, *s_raw_hint;
static lv_obj_t *s_live_footer_graph[2], *s_live_footer_raw[2];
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
static const int s_face_y[4] = {144, 168, 118, 144};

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

static lv_obj_t *text_wrap(lv_obj_t *parent, const char *value, const lv_font_t *font,
                           uint32_t color, int x, int y, int width)
{
    lv_obj_t *label = text(parent, value, font, color, x, y, width);
    lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_WRAP);
    return label;
}

static void set_text_color(lv_obj_t *label, uint32_t color)
{
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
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

static void build_stick(lv_obj_t *graph, int x, int y, int side)
{
    lv_obj_t *disc = box(graph, x, y, 64, 64, C_WHITE, LV_RADIUS_CIRCLE);
    lv_obj_set_style_border_width(disc, 2, 0);
    lv_obj_set_style_border_color(disc, lv_color_hex(C_LINE), 0);
    box(disc, 4, 31, 56, 1, C_LINE, 0);
    box(disc, 31, 4, 1, 56, C_LINE, 0);
    s_stick_dot[side] = box(disc, 26, 26, 12, 12, C_BLUE, LV_RADIUS_CIRCLE);
    s_stick_label[side] = text(graph, "", &gamepad_cjk_16, C_MUTED, x, y + 66, 64);
    lv_obj_set_style_text_align(s_stick_label[side], LV_TEXT_ALIGN_CENTER, 0);
}

static lv_obj_t *round_button(lv_obj_t *parent, int x, int y, int w, int h,
                              const char *label_text, lv_obj_t **label_out)
{
    lv_obj_t *button = box(parent, x, y, w, h, C_WHITE, w == h ? LV_RADIUS_CIRCLE : 4);
    lv_obj_set_style_border_width(button, 1, 0);
    lv_obj_set_style_border_color(button, lv_color_hex(C_LINE), 0);
    lv_obj_t *label = text(button, label_text, &gamepad_cjk_16, C_INK, 0, 0, w);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(label);
    if (label_out) *label_out = label;
    return button;
}

static void build_devices_page(lv_obj_t *page)
{
    header(page, PAGE_DEVICES, TXT_APP_TITLE, TXT_BADGE_SCANNING, C_BLUE);

    lv_obj_t *card = box(page, 14, 46, 212, 72, C_PALE, 7);
    lv_obj_t *hint = text_wrap(card, TXT_LIST_HINT, &gamepad_cjk_16, C_INK, 8, 4, 196);
    lv_obj_set_style_text_align(hint, LV_TEXT_ALIGN_LEFT, 0);
    s_list_hint2 = text(card, TXT_LIST_HINT2, &gamepad_cjk_16, C_MUTED, 8, 42, 196);

    for (int i = 0; i < 4; ++i) {
        s_rows[i] = box(page, 14, 122 + i * 36, 212, 34, C_WHITE, 6);
        s_row_name[i] = text(s_rows[i], "", &gamepad_cjk_16, C_INK, 8, 1, 196);
        s_row_detail[i] = text(s_rows[i], "", &gamepad_cjk_16, C_MUTED, 8, 17, 196);
    }

    footer(page, TXT_FOOTER_LIST, TXT_FOOTER_UNPAIR);
}

static void build_connecting_page(lv_obj_t *page)
{
    header(page, PAGE_CONNECTING, TXT_CONNECT_TITLE, TXT_BADGE_PAIRING, C_BLUE);
    s_conn_name = text(page, "", &gamepad_cjk_16, C_MUTED, 16, 46, 208);

    for (int i = 0; i < 4; ++i) {
        s_step_circle[i] = box(page, 32, 84 + i * 40, 22, 22, C_LINE, LV_RADIUS_CIRCLE);
        s_step_label[i] = text(page, s_step_text[i], &gamepad_cjk_16, C_MUTED,
                               56, 88 + i * 40, 170);
    }

    footer(page, TXT_FOOTER_CONNECT, TXT_FOOTER_CANCEL);
}

static void build_live_page(lv_obj_t *page)
{
    header(page, PAGE_LIVE, TXT_LIVE_TITLE, TXT_BADGE_CONNECTED, C_GREEN);
    s_live_count = text(page, "", &gamepad_cjk_16, C_MUTED, 16, 42, 208);

    s_graph = box(page, 0, 62, 240, 216, C_BG, 0);
    build_stick(s_graph, 36, 2, 0);
    build_stick(s_graph, 140, 2, 1);

    for (int i = 0; i < 4; ++i)
        s_shoulder[i] = round_button(s_graph, 16 + i * 53, 88, 50, 24,
                                     s_shoulder_text[i], &s_shoulder_label[i]);

    static const int dpad_x[4] = {50, 50, 76, 24};
    static const int dpad_y[4] = {116, 164, 140, 140};
    for (int i = 0; i < 4; ++i)
        s_dpad[i] = round_button(s_graph, dpad_x[i], dpad_y[i], 24, 24,
                                 s_dpad_text[i], &s_dpad_label[i]);

    for (int i = 0; i < 4; ++i)
        s_face[i] = round_button(s_graph, s_face_x[i], s_face_y[i], 26, 26,
                                 s_face_text[i], &s_face_label[i]);

    for (int i = 0; i < 4; ++i)
        s_small[i] = round_button(s_graph, 16 + i * 53, 196, 50, 20,
                                  s_small_text[i], &s_small_label[i]);

    s_raw = box(page, 0, 62, 240, 216, C_BG, 0);
    s_raw_summary[0] = text(s_raw, "", &gamepad_cjk_16, C_MUTED, 16, 4, 208);
    s_raw_summary[1] = text(s_raw, "", &gamepad_cjk_16, C_MUTED, 16, 22, 208);
    s_raw_report = text(s_raw, "", &gamepad_cjk_16, C_MUTED, 16, 40, 208);

    for (int i = 0; i < 15; ++i) {
        int x = 15 + (i % 3) * 71;
        int y = 58 + (i / 3) * 20;
        s_raw_cell[i] = box(s_raw, x, y, 68, 18, C_WHITE, 3);
        s_raw_text[i] = text(s_raw_cell[i], "", &gamepad_cjk_16, C_INK, 0, 0, 68);
        lv_obj_set_style_text_align(s_raw_text[i], LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_center(s_raw_text[i]);
    }

    lv_obj_t *raw_card = box(s_raw, 14, 162, 212, 48, C_PALE, 7);
    s_raw_title = text(raw_card, "", &gamepad_cjk_16, C_INK, 8, 4, 196);
    s_raw_hint = text(raw_card, "", &gamepad_cjk_16, C_MUTED, 8, 23, 196);

    box(page, 16, 280, 208, 1, C_LINE, 0);
    s_live_footer_graph[0] = text(page, TXT_FOOTER_LIVE, &gamepad_cjk_16, C_INK,
                                  16, 284, 208);
    s_live_footer_graph[1] = text(page, TXT_FOOTER_PRESS, &gamepad_cjk_16, C_MUTED,
                                  16, 302, 208);
    s_live_footer_raw[0] = text(page, TXT_FOOTER_RAW, &gamepad_cjk_16, C_INK,
                                16, 284, 208);
    s_live_footer_raw[1] = text(page, TXT_FOOTER_RAW_HINT, &gamepad_cjk_16, C_MUTED,
                                16, 302, 208);
    for (int i = 0; i < 2; ++i) {
        lv_obj_set_style_text_align(s_live_footer_graph[i], LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_align(s_live_footer_raw[i], LV_TEXT_ALIGN_CENTER, 0);
    }
}

static void build_forget_page(lv_obj_t *page)
{
    header(page, PAGE_FORGET, TXT_FORGET_TITLE, TXT_BADGE_CONFIRM, C_RED);
    s_forget_name = text(page, "", &gamepad_cjk_16, C_INK, 16, 56, 208);
    text_wrap(page, TXT_FORGET_QUESTION, &gamepad_cjk_16, C_INK, 20, 108, 200);
    text_wrap(page, TXT_FORGET_HINT, &gamepad_cjk_16, C_MUTED, 20, 150, 200);

    lv_obj_t *action = box(page, 20, 204, 200, 42, C_RED, 7);
    lv_obj_t *label = text(action, TXT_FORGET_ACTION, &gamepad_cjk_16, C_WHITE,
                           0, 0, 200);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(label);

    footer(page, TXT_FORGET_CANCEL, NULL);
}

static void build_error_page(lv_obj_t *page)
{
    header(page, PAGE_ERROR, TXT_APP_TITLE, TXT_BADGE_ERROR, C_RED);
    s_error_label = text_wrap(page, TXT_ERR_BLE, &gamepad_cjk_20, C_RED,
                              20, 120, 200);
    lv_obj_set_style_text_align(s_error_label, LV_TEXT_ALIGN_CENTER, 0);
}

void gamepad_view_activate(void)
{
    if (s_root) lv_screen_load(s_root);
}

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

static void update_button(lv_obj_t *button, lv_obj_t *label, bool down,
                          uint32_t pressed_ms, uint32_t now)
{
    uint32_t color = button_color(down, pressed_ms, now);
    lv_obj_set_style_bg_color(button, lv_color_hex(color), 0);
    set_text_color(label, down ? C_WHITE : C_INK);
}

static void update_devices(const gamepad_ui_t *ui, uint32_t now)
{
    unsigned indices[GAMEPAD_MAX_PEERS];
    unsigned n = gamepad_ui_visible(ui, indices);
    bool passkey = strstr(ui->error, "passkey") != NULL;
    bool no_hid = strstr(ui->error, "no BLE HID") != NULL;
    const char *badge = no_hid ? TXT_BADGE_UNSUPPORTED
                     : ui->error[0] ? TXT_BADGE_RETRY
                     : TXT_BADGE_SCANNING;
    uint32_t badge_color = ui->error[0] ? C_RED : C_BLUE;
    lv_label_set_text(s_badge_label[PAGE_DEVICES], badge);
    lv_obj_set_style_bg_color(s_badge_box[PAGE_DEVICES],
                              lv_color_hex(badge_color), 0);
    lv_label_set_text(s_list_hint2,
                      passkey ? TXT_ERR_PASSKEY
                      : ui->error[0] ? TXT_ERR_CONNECT
                      : n ? TXT_LIST_HINT2 : TXT_LIST_EMPTY2);

    unsigned rows = n + 3;
    unsigned selected = ui->selected < rows ? ui->selected : 0;
    unsigned first = selected >= 4 ? selected - 3 : 0;

    for (unsigned row = 0; row < 4; ++row) {
        unsigned index = first + row;
        if (index >= rows) {
            lv_obj_add_flag(s_rows[row], LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        lv_obj_remove_flag(s_rows[row], LV_OBJ_FLAG_HIDDEN);
        bool focus = index == selected;
        lv_obj_set_style_bg_color(s_rows[row],
                                  lv_color_hex(focus ? C_BLUE : C_WHITE), 0);

        if (index < n) {
            const gamepad_peer_t *peer = &ui->peers[indices[index]];
            char name[40];
            gamepad_ui_display_name(peer->name, name, sizeof(name));
            lv_label_set_text(s_row_name[row], name);

            char detail[96];
            bool online = peer->seen &&
                          (uint32_t)(now - ui->seen_ms[indices[index]]) < 15000;
            if (online) {
                snprintf(detail, sizeof(detail), "%02X:%02X:%02X  %d dBm  %s",
                         (unsigned)peer->address[2], (unsigned)peer->address[1], (unsigned)peer->address[0],
                         peer->rssi,
                         peer->saved ? TXT_LIST_SAVED : TXT_LIST_SELECTABLE);
            } else {
                snprintf(detail, sizeof(detail), "%02X:%02X:%02X  %s",
                         (unsigned)peer->address[2], (unsigned)peer->address[1], (unsigned)peer->address[0],
                         peer->saved ? TXT_LIST_SAVED_DETAIL : TXT_LIST_LOST_DETAIL);
            }
            lv_label_set_text(s_row_detail[row], detail);
        } else if (index == n) {
            lv_label_set_text(s_row_name[row], TXT_LIST_REFRESH);
            lv_label_set_text(s_row_detail[row], "");
        } else if (index == n + 1) {
            lv_label_set_text(s_row_name[row],
                              ui->show_all ? TXT_LIST_ONLY_GAMEPAD : TXT_LIST_SHOW_ALL);
            lv_label_set_text(s_row_detail[row], "");
        } else {
            lv_label_set_text(s_row_name[row], TXT_LIST_MENU);
            lv_label_set_text(s_row_detail[row], "");
        }
        set_text_color(s_row_name[row], focus ? C_WHITE : C_INK);
        set_text_color(s_row_detail[row], focus ? C_WHITE : C_MUTED);
    }
}

static void update_connecting(const gamepad_ui_t *ui)
{
    char name[40];
    gamepad_ui_display_name(ui->active.name, name, sizeof(name));
    lv_label_set_text(s_conn_name, name);

    int step = ui->link == GP_PAIRING ? 1
             : ui->link == GP_DISCOVERING ? 2
             : ui->link == GP_READY ? 3 : 0;
    for (int i = 0; i < 4; ++i) {
        bool active = i <= step;
        lv_obj_set_style_bg_color(s_step_circle[i],
                                  lv_color_hex(active ? C_BLUE : C_LINE), 0);
        set_text_color(s_step_label[i], active ? C_INK : C_MUTED);
    }
}

static void update_graph(const gamepad_ui_t *ui, uint32_t now)
{
    for (int side = 0; side < 2; ++side) {
        unsigned axis = side ? 3 : 0;
        int dx = gamepad_ui_axis(ui, axis, 24);
        int dy = gamepad_ui_axis(ui, axis + 1, 24);
        lv_obj_set_pos(s_stick_dot[side], 26 + dx, 26 + dy);

        char label[32];
        if ((ui->input.axes_present & (3u << axis)) == (3u << axis)) {
            snprintf(label, sizeof(label), TXT_AXIS_FORMAT,
                     side ? TXT_STICK_RIGHT : TXT_STICK_LEFT,
                     (long)ui->input.axes[axis], (long)ui->input.axes[axis + 1]);
        } else {
            snprintf(label, sizeof(label), "%s -- / --",
                     side ? TXT_STICK_RIGHT : TXT_STICK_LEFT);
        }
        lv_label_set_text(s_stick_label[side], label);
    }

    uint8_t pad = gamepad_ui_dpad(ui);
    for (int i = 0; i < 4; ++i)
        update_button(s_dpad[i], s_dpad_label[i], pad & (1u << i),
                      ui->dpad_pressed_ms[i], now);

    for (int i = 0; i < 4; ++i) {
        update_button(s_shoulder[i], s_shoulder_label[i],
                      ui->input.buttons & (1u << (i + 4)),
                      ui->button_pressed_ms[i + 4], now);
        update_button(s_face[i], s_face_label[i],
                      ui->input.buttons & (1u << i),
                      ui->button_pressed_ms[i], now);
        update_button(s_small[i], s_small_label[i],
                      ui->input.buttons & (1u << (i + 8)),
                      ui->button_pressed_ms[i + 8], now);
    }
}

static void update_raw(const gamepad_ui_t *ui, uint32_t now)
{
    char summary[64];
    snprintf(summary, sizeof(summary), TXT_RAW_RECEIVED,
             (unsigned long)ui->packets, (unsigned long)ui->bad_packets);
    lv_label_set_text(s_raw_summary[0], summary);
    snprintf(summary, sizeof(summary), TXT_RAW_CHANGED,
             (unsigned long)ui->reports, (unsigned)ui->raw_length);
    lv_label_set_text(s_raw_summary[1], summary);
    snprintf(summary, sizeof(summary), TXT_RAW_REPORT, (unsigned)ui->report_id, (unsigned)ui->raw_length);
    lv_label_set_text(s_raw_report, summary);

    for (int i = 0; i < 15; ++i) {
        bool present = i < ui->raw_length;
        bool changed = present && ui->changed_ms[i] &&
                       (uint32_t)(now - ui->changed_ms[i]) < 700;
        lv_obj_set_style_bg_color(s_raw_cell[i],
                                  lv_color_hex(changed ? C_BLUE : C_WHITE), 0);
        set_text_color(s_raw_text[i], changed ? C_WHITE : present ? C_INK : C_MUTED);
        char value[16];
        if (present) snprintf(value, sizeof(value), "%02d: %02X", i, (unsigned)ui->raw[i]);
        else snprintf(value, sizeof(value), "%02d: --", i);
        lv_label_set_text(s_raw_text[i], value);
    }

    const char *title = TXT_RAW_TITLE;
    const char *hint = TXT_FOOTER_RAW_HINT;
    if (ui->vendor) {
        switch (ui->protocol_stage) {
        case IINE_IDENTIFY: title = TXT_STAGE_IDENTIFY; hint = TXT_STAGE_KEEP; break;
        case IINE_CAPABILITIES: title = TXT_STAGE_CAPS; hint = TXT_STAGE_KEEP; break;
        case IINE_STARTING: title = TXT_STAGE_STARTING; hint = TXT_STAGE_KEEP; break;
        case IINE_WAITING: title = TXT_STAGE_WAITING; hint = TXT_STAGE_MOVE; break;
        case IINE_RECEIVING: title = TXT_STAGE_RECEIVING; hint = TXT_STAGE_CHANGED; break;
        case IINE_NO_INPUT: title = TXT_STAGE_NO_INPUT; hint = TXT_STAGE_NO_INPUT_HINT; break;
        case IINE_UNKNOWN: title = TXT_STAGE_UNKNOWN; hint = TXT_STAGE_UNKNOWN_HINT; break;
        default: break;
        }
        if (ui->decoded) {
            title = TXT_STAGE_RECEIVING;
            hint = TXT_STAGE_CHANGED;
        }
    } else if (ui->reports && !ui->decoded) {
        title = TXT_RAW_UNKNOWN_TITLE;
        hint = TXT_RAW_UNKNOWN_HINT;
    }
    lv_label_set_text(s_raw_title, title);
    lv_label_set_text(s_raw_hint, hint);
}

static void update_live(const gamepad_ui_t *ui, uint32_t now)
{
    const char *badge = TXT_BADGE_CONNECTED;
    uint32_t badge_color = C_GREEN;
    if (ui->vendor) {
        if (ui->protocol_stage == IINE_RECEIVING) {
            badge = TXT_BADGE_RECEIVING;
        } else if (ui->protocol_stage == IINE_NO_INPUT ||
                   ui->protocol_stage == IINE_UNKNOWN) {
            badge = TXT_BADGE_ADAPTING;
            badge_color = C_RED;
        } else {
            badge_color = C_BLUE;
        }
    }
    lv_label_set_text(s_badge_label[PAGE_LIVE], badge);
    lv_obj_set_style_bg_color(s_badge_box[PAGE_LIVE],
                              lv_color_hex(badge_color), 0);

    char count[64];
    const char *state = ui->reports == 0 ? TXT_LIVE_WAIT
                      : ui->decoded ? TXT_LIVE_DECODED : TXT_LIVE_RAW;
    snprintf(count, sizeof(count), TXT_LIVE_COUNT,
             (unsigned long)ui->reports, state);
    lv_label_set_text(s_live_count, count);

    if (ui->raw_view) {
        lv_obj_add_flag(s_graph, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(s_raw, LV_OBJ_FLAG_HIDDEN);
        for (int i = 0; i < 2; ++i) {
            lv_obj_add_flag(s_live_footer_graph[i], LV_OBJ_FLAG_HIDDEN);
            lv_obj_remove_flag(s_live_footer_raw[i], LV_OBJ_FLAG_HIDDEN);
        }
        update_raw(ui, now);
    } else {
        lv_obj_add_flag(s_raw, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(s_graph, LV_OBJ_FLAG_HIDDEN);
        for (int i = 0; i < 2; ++i) {
            lv_obj_add_flag(s_live_footer_raw[i], LV_OBJ_FLAG_HIDDEN);
            lv_obj_remove_flag(s_live_footer_graph[i], LV_OBJ_FLAG_HIDDEN);
        }
        update_graph(ui, now);
    }
}

static void update_forget(const gamepad_ui_t *ui)
{
    char name[40];
    gamepad_ui_display_name(ui->active.name, name, sizeof(name));
    lv_label_set_text(s_forget_name, name);
}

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
    for (int i = 0; i < PAGE_COUNT; ++i)
        lv_obj_add_flag(s_pages[i], LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(s_pages[page], LV_OBJ_FLAG_HIDDEN);

    if (page == PAGE_DEVICES) update_devices(ui, now);
    else if (page == PAGE_CONNECTING) update_connecting(ui);
    else if (page == PAGE_LIVE) update_live(ui, now);
    else update_forget(ui);
}

void gamepad_view_show_error(const char *message)
{
    if (!s_root) return;
    s_error_active = true;
    for (int i = 0; i < PAGE_COUNT; ++i)
        lv_obj_add_flag(s_pages[i], LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(s_pages[PAGE_ERROR], LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(s_error_label, message ? message : TXT_ERR_BLE);
}
