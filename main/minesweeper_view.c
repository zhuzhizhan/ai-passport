#include "minesweeper_view.h"
#include "app_ui.h"
#include "gamepad_text.h"
#include <stdio.h>
#include <string.h>

#define C_HIDDEN 0xD9E7EC
#define C_CURSOR 0xFFD928
#define C_FLAG   0xFFB23E

static lv_obj_t *s_screen;
static lv_obj_t *s_page_connect;
static lv_obj_t *s_connect_badge_box;
static lv_obj_t *s_connect_badge_label;
static lv_obj_t *s_connect_hint;
static lv_obj_t *s_connect_status;
static lv_obj_t *s_connect_row[4];
static lv_obj_t *s_connect_name[4];
static lv_obj_t *s_connect_detail[4];
static lv_obj_t *s_page_diff;
static lv_obj_t *s_page_game;
static lv_obj_t *s_battery;

static lv_obj_t *s_diff_row[4];
static lv_obj_t *s_diff_name[4];
static lv_obj_t *s_diff_detail[4];

static lv_obj_t *s_game_title;
static lv_obj_t *s_game_badge_box;
static lv_obj_t *s_game_badge_label;
static lv_obj_t *s_time;
static lv_obj_t *s_remaining;
static lv_obj_t *s_board;
static lv_obj_t *s_overlay;
static lv_obj_t *s_overlay_title;
static lv_obj_t *s_overlay_hint;
static lv_obj_t *s_overlay_extra;

static ms_game_t s_game;
static uint32_t s_draw_revision;
static int s_draw_level = -1;
static uint32_t s_last_seconds = UINT32_MAX;
static ms_view_page_t s_last_page = MS_VIEW_CONNECT;

static const char *const s_level_name[MS_LEVEL_COUNT] = {
    TXT_MS_EASY, TXT_MS_MEDIUM, TXT_MS_HARD,
};
static const char *const s_level_detail[MS_LEVEL_COUNT] = {
    TXT_MS_EASY_DETAIL, TXT_MS_MEDIUM_DETAIL, TXT_MS_HARD_DETAIL,
};
static const uint32_t s_number_color[9] = {
    0,
    0x1B5BDD, 0x00775A, 0xB1312A, 0x5B3FA0,
    0x8A3B00, 0x007A8A, 0x17273E, 0x586B83,
};

static uint32_t cell_bg(size_t i)
{
    if (s_game.status == MS_LOST) {
        bool mine = s_game.mine[i];
        bool flagged = s_game.state[i] == 2;
        if ((mine && !flagged) || (!mine && flagged)) return APP_RED;
    }
    if (s_game.state[i] == 1) return APP_WHITE;
    return C_HIDDEN;
}

static bool cell_text(size_t i, char *buf, size_t size, uint32_t *color)
{
    bool lost = s_game.status == MS_LOST;
    bool mine = s_game.mine[i];
    uint8_t state = s_game.state[i];

    if (lost && mine && state != 2) {
        snprintf(buf, size, "*");
        *color = APP_WHITE;
        return true;
    }
    if (lost && !mine && state == 2) {
        snprintf(buf, size, "X");
        *color = APP_WHITE;
        return true;
    }
    if (state == 2) {
        snprintf(buf, size, "F");
        *color = C_FLAG;
        return true;
    }
    if (state == 1 && s_game.adjacent[i] > 0) {
        snprintf(buf, size, "%u", s_game.adjacent[i]);
        *color = s_number_color[s_game.adjacent[i] <= 8 ? s_game.adjacent[i] : 8];
        return true;
    }
    return false;
}

static void board_draw(lv_event_t *event)
{
    lv_layer_t *layer = lv_event_get_layer(event);
    lv_obj_t *obj = lv_event_get_target(event);
    lv_area_t coords;
    lv_obj_get_coords(obj, &coords);

    const int cell = ms_levels[s_game.level].cell_size;
    for (uint8_t y = 0; y < s_game.height; ++y) {
        for (uint8_t x = 0; x < s_game.width; ++x) {
            size_t i = (size_t)y * s_game.width + x;
            lv_area_t area = {
                coords.x1 + x * cell,
                coords.y1 + y * cell,
                coords.x1 + (x + 1) * cell - 2,
                coords.y1 + (y + 1) * cell - 2,
            };

            lv_draw_rect_dsc_t rect;
            lv_draw_rect_dsc_init(&rect);
            rect.radius = 2;
            rect.bg_opa = LV_OPA_COVER;
            rect.bg_color = lv_color_hex(cell_bg(i));
            lv_draw_rect(layer, &rect, &area);

            char text[4];
            uint32_t color;
            if (cell_text(i, text, sizeof(text), &color)) {
                lv_draw_label_dsc_t label;
                lv_draw_label_dsc_init(&label);
                label.font = &lv_font_montserrat_14;
                label.color = lv_color_hex(color);
                label.text = text;
                label.text_local = true;

                lv_point_t size;
                lv_text_get_size(&size, text, label.font, 0, 0,
                                 LV_COORD_MAX, LV_TEXT_FLAG_NONE);
                lv_area_t target = { 0, 0, size.x - 1, size.y - 1 };
                lv_area_align(&area, &target, LV_ALIGN_CENTER, 0, 0);
                lv_draw_label(layer, &label, &target);
            }

            if (s_game.status == MS_PLAYING &&
                i == (size_t)s_game.cy * s_game.width + s_game.cx) {
                lv_draw_rect_dsc_t cursor;
                lv_draw_rect_dsc_init(&cursor);
                cursor.radius = 2;
                cursor.bg_opa = LV_OPA_TRANSP;
                cursor.border_opa = LV_OPA_COVER;
                cursor.border_width = 2;
                cursor.border_color = lv_color_hex(C_CURSOR);
                lv_draw_rect(layer, &cursor, &area);
            }
        }
    }
}

static void build_connect_page(void)
{
    s_page_connect = app_ui_box(s_screen, 0, 0, 240, 320, APP_BG, 0);
    lv_obj_add_flag(s_page_connect, LV_OBJ_FLAG_HIDDEN);
    app_ui_header(s_page_connect, TXT_CONNECT_TITLE, TXT_BADGE_SCANNING,
                  APP_BLUE, &s_connect_badge_box, &s_connect_badge_label);

    lv_obj_t *card = app_ui_box(s_page_connect, 14, 46, 212, 64, APP_PALE, 7);
    s_connect_hint = app_ui_text_wrap(card, TXT_LIST_HINT, &gamepad_cjk_16,
                                      APP_INK, 8, 4, 196);
    s_connect_status = app_ui_text(card, TXT_LIST_EMPTY, &gamepad_cjk_16,
                                   APP_MUTED, 8, 42, 196);

    for (int i = 0; i < 4; ++i) {
        s_connect_row[i] = app_ui_box(s_page_connect, 14, 116 + i * 36,
                                      212, 34, APP_WHITE, 6);
        s_connect_name[i] = app_ui_text(s_connect_row[i], "", &gamepad_cjk_16,
                                        APP_INK, 8, 1, 196);
        s_connect_detail[i] = app_ui_text(s_connect_row[i], "", &gamepad_cjk_16,
                                          APP_MUTED, 8, 17, 196);
    }
    app_ui_footer(s_page_connect, TXT_FOOTER_LIST, TXT_MS_NEED_FOOTER);
}

static void build_difficulty_page(void)
{
    s_page_diff = app_ui_box(s_screen, 0, 0, 240, 320, APP_BG, 0);
    lv_obj_add_flag(s_page_diff, LV_OBJ_FLAG_HIDDEN);
    app_ui_header(s_page_diff, TXT_MS_DIFFICULTY_TITLE, TXT_MS_TITLE,
                  APP_BLUE, NULL, NULL);

    for (int i = 0; i < 4; ++i) {
        s_diff_row[i] = app_ui_box(s_page_diff, 14, 64 + i * 52, 212, 48,
                                   APP_WHITE, 7);
        s_diff_name[i] = app_ui_text(s_diff_row[i], "", &gamepad_cjk_20,
                                     APP_INK, 8, 2, 196);
        s_diff_detail[i] = app_ui_text(s_diff_row[i], "", &gamepad_cjk_16,
                                       APP_MUTED, 8, 24, 196);
    }
    app_ui_footer(s_page_diff, TXT_MS_FOOTER_DIFFICULTY,
                  TXT_MS_FOOTER_DIFFICULTY2);
}

static void build_game_page(void)
{
    s_page_game = app_ui_box(s_screen, 0, 0, 240, 320, APP_BG, 0);
    lv_obj_add_flag(s_page_game, LV_OBJ_FLAG_HIDDEN);
    s_game_title = app_ui_header(s_page_game, TXT_MS_TITLE,
                                 TXT_MS_STATUS_PLAYING, APP_BLUE,
                                 &s_game_badge_box, &s_game_badge_label);

    s_time = app_ui_text(s_page_game, "", &gamepad_cjk_16, APP_MUTED,
                         16, 42, 100);
    s_remaining = app_ui_text(s_page_game, "", &gamepad_cjk_16, APP_MUTED,
                              116, 42, 108);
    lv_obj_set_style_text_align(s_remaining, LV_TEXT_ALIGN_RIGHT, 0);

    s_board = app_ui_box(s_page_game, 12, 62, 10, 10, APP_BG, 0);
    lv_obj_set_style_bg_opa(s_board, LV_OPA_TRANSP, 0);
    lv_obj_add_event_cb(s_board, board_draw, LV_EVENT_DRAW_MAIN, NULL);

    s_overlay = app_ui_box(s_page_game, 20, 92, 200, 120, APP_WHITE, 8);
    lv_obj_set_style_border_width(s_overlay, 2, 0);
    lv_obj_set_style_border_color(s_overlay, lv_color_hex(APP_LINE), 0);
    s_overlay_title = app_ui_text(s_overlay, "", &gamepad_cjk_20,
                                  APP_INK, 0, 0, 200);
    lv_obj_set_style_text_align(s_overlay_title, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(s_overlay_title, LV_ALIGN_TOP_MID, 0, 10);
    s_overlay_hint = app_ui_text(s_overlay, "", &gamepad_cjk_16,
                                 APP_MUTED, 0, 0, 184);
    lv_obj_set_style_text_align(s_overlay_hint, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(s_overlay_hint, LV_ALIGN_TOP_MID, 0, 44);
    s_overlay_extra = app_ui_text_wrap(s_overlay, "", &gamepad_cjk_16,
                                       APP_MUTED, 0, 0, 184);
    lv_obj_set_style_text_align(s_overlay_extra, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(s_overlay_extra, LV_ALIGN_TOP_MID, 0, 70);

    app_ui_footer(s_page_game, TXT_MS_FOOTER_GAME, TXT_MS_FOOTER_GAME2);
}

void ms_view_init(void)
{
    s_screen = app_ui_screen_create();
    build_connect_page();
    build_difficulty_page();
    build_game_page();
    s_battery = app_ui_battery(s_screen);
    ms_start(&s_game, MS_EASY, 1, 0);
}

void ms_view_activate(void)
{
    if (s_screen) lv_screen_load(s_screen);
}

static void update_connect(const gamepad_ui_t *pad, unsigned selected, uint32_t now)
{
    bool passkey = strstr(pad->error, "passkey") != NULL;
    const char *badge = TXT_BADGE_SCANNING;
    uint32_t color = APP_BLUE;
    if (pad->error[0]) {
        badge = TXT_BADGE_RETRY;
        color = APP_RED;
    } else if (pad->link == GP_CONNECTING || pad->link == GP_PAIRING ||
               pad->link == GP_DISCOVERING) {
        badge = TXT_BADGE_PAIRING;
    }
    lv_label_set_text(s_connect_badge_label, badge);
    lv_obj_set_style_bg_color(s_connect_badge_box, lv_color_hex(color), 0);

    unsigned indices[GAMEPAD_MAX_PEERS];
    unsigned n = gamepad_ui_visible(pad, indices);
    lv_label_set_text(s_connect_status,
                      passkey ? TXT_ERR_PASSKEY
                      : pad->error[0] ? TXT_ERR_CONNECT
                      : n ? TXT_LIST_HINT2 : TXT_LIST_EMPTY);

    unsigned rows = n + 2;
    if (selected >= rows) selected = rows - 1;
    unsigned first = selected >= 4 ? selected - 3 : 0;
    for (unsigned row = 0; row < 4; ++row) {
        unsigned index = first + row;
        if (index >= rows) {
            lv_obj_add_flag(s_connect_row[row], LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        lv_obj_remove_flag(s_connect_row[row], LV_OBJ_FLAG_HIDDEN);
        bool focus = index == selected;
        lv_obj_set_style_bg_color(s_connect_row[row],
                                  lv_color_hex(focus ? APP_BLUE : APP_WHITE), 0);
        if (index < n) {
            const gamepad_peer_t *peer = &pad->peers[indices[index]];
            char name[40];
            gamepad_ui_display_name(peer->name, name, sizeof(name));
            lv_label_set_text(s_connect_name[row], name);
            char detail[96];
            bool online = peer->seen &&
                          (uint32_t)(now - pad->seen_ms[indices[index]]) < 15000;
            if (online) {
                snprintf(detail, sizeof(detail), "%02X:%02X:%02X  %d dBm  %s",
                         (unsigned)peer->address[2], (unsigned)peer->address[1],
                         (unsigned)peer->address[0], peer->rssi,
                         peer->saved ? TXT_LIST_SAVED : TXT_LIST_SELECTABLE);
            } else {
                snprintf(detail, sizeof(detail), "%02X:%02X:%02X  %s",
                         (unsigned)peer->address[2], (unsigned)peer->address[1],
                         (unsigned)peer->address[0],
                         peer->saved ? TXT_LIST_SAVED_DETAIL : TXT_LIST_LOST_DETAIL);
            }
            lv_label_set_text(s_connect_detail[row], detail);
        } else if (index == n) {
            lv_label_set_text(s_connect_name[row], TXT_LIST_REFRESH);
            lv_label_set_text(s_connect_detail[row], "");
        } else {
            lv_label_set_text(s_connect_name[row],
                              pad->show_all ? TXT_LIST_ONLY_GAMEPAD : TXT_LIST_SHOW_ALL);
            lv_label_set_text(s_connect_detail[row], "");
        }
        app_ui_set_text_color(s_connect_name[row], focus ? APP_WHITE : APP_INK);
        app_ui_set_text_color(s_connect_detail[row], focus ? APP_WHITE : APP_MUTED);
    }
}

static void update_difficulty(unsigned selected, const uint32_t best[MS_LEVEL_COUNT],
                              bool has_game)
{
    const unsigned count = has_game ? 4 : 3;
    if (selected >= count) selected = count - 1;

    for (int slot = 0; slot < 4; ++slot) {
        if ((unsigned)slot >= count) {
            lv_obj_add_flag(s_diff_row[slot], LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        lv_obj_remove_flag(s_diff_row[slot], LV_OBJ_FLAG_HIDDEN);
        bool focus = (unsigned)slot == selected;
        lv_obj_set_style_bg_color(s_diff_row[slot],
                                  lv_color_hex(focus ? APP_BLUE : APP_WHITE), 0);

        char detail[64];
        if (has_game && slot == 0) {
            lv_label_set_text(s_diff_name[slot], TXT_MS_RESUME);
            lv_label_set_text(s_diff_detail[slot], TXT_MS_RESUME_DETAIL);
        } else {
            int level = slot - (has_game ? 1 : 0);
            char best_text[32];
            if (best[level]) snprintf(best_text, sizeof(best_text), TXT_MS_BEST,
                                      (unsigned long)best[level]);
            else snprintf(best_text, sizeof(best_text), "%s", TXT_MS_NO_BEST);
            snprintf(detail, sizeof(detail), "%s  %s", s_level_detail[level],
                     best_text);
            lv_label_set_text(s_diff_name[slot], s_level_name[level]);
            lv_label_set_text(s_diff_detail[slot], detail);
        }
        app_ui_set_text_color(s_diff_name[slot], focus ? APP_WHITE : APP_INK);
        app_ui_set_text_color(s_diff_detail[slot], focus ? APP_WHITE : APP_MUTED);
    }
}

static void show_overlay(const char *title, const char *hint, const char *extra,
                         uint32_t color)
{
    lv_obj_remove_flag(s_overlay, LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(s_overlay_title, title);
    lv_obj_set_style_text_color(s_overlay_title, lv_color_hex(color), 0);
    lv_label_set_text(s_overlay_hint, hint ? hint : "");
    lv_label_set_text(s_overlay_extra, extra ? extra : "");
    if (extra && extra[0]) lv_obj_remove_flag(s_overlay_extra, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(s_overlay_extra, LV_OBJ_FLAG_HIDDEN);
}

static void update_game(const ms_game_t *game, uint32_t now, bool new_record,
                        bool connected)
{
    char buf[64];
    snprintf(buf, sizeof(buf), TXT_MS_GAME_TITLE, s_level_name[game->level]);
    lv_label_set_text(s_game_title, buf);

    const char *badge = TXT_MS_STATUS_PLAYING;
    uint32_t badge_color = APP_BLUE;
    if (!connected) {
        badge = TXT_MS_NOT_CONNECTED;
        badge_color = APP_RED;
    } else if (game->status == MS_WON) {
        badge = TXT_MS_STATUS_WON;
        badge_color = APP_GREEN;
    } else if (game->status == MS_LOST) {
        badge = TXT_MS_STATUS_LOST;
        badge_color = APP_RED;
    } else if (game->paused) {
        badge = TXT_MS_STATUS_PAUSED;
    }
    lv_label_set_text(s_game_badge_label, badge);
    lv_obj_set_style_bg_color(s_game_badge_box, lv_color_hex(badge_color), 0);

    uint32_t seconds = ms_elapsed_ms(game, now) / 1000;
    if (seconds != s_last_seconds) {
        snprintf(buf, sizeof(buf), TXT_MS_TIME, (unsigned long)seconds);
        lv_label_set_text(s_time, buf);
        s_last_seconds = seconds;
    }
    snprintf(buf, sizeof(buf), TXT_MS_REMAINING, ms_remaining(game));
    lv_label_set_text(s_remaining, buf);

    int cell = ms_levels[game->level].cell_size;
    int width = game->width * cell;
    int height = game->height * cell;
    lv_obj_set_pos(s_board, (240 - width) / 2, 62);
    lv_obj_set_size(s_board, width, height);

    s_game = *game;
    if (game->revision != s_draw_revision || game->level != s_draw_level) {
        s_draw_revision = game->revision;
        s_draw_level = game->level;
        lv_obj_invalidate(s_board);
    }

    if (!connected) {
        show_overlay(TXT_MS_DISCONNECTED_TITLE, TXT_MS_DISCONNECTED_HINT,
                     TXT_MS_DISCONNECTED_FOOTER, APP_RED);
    } else if (game->paused) {
        show_overlay(TXT_MS_PAUSED_TITLE, TXT_MS_PAUSED_HINT, NULL, APP_BLUE);
    } else if (game->status == MS_WON) {
        snprintf(buf, sizeof(buf), TXT_MS_RESULT_TIME,
                 (unsigned long)(ms_elapsed_ms(game, now) / 1000));
        show_overlay(TXT_MS_WON_TITLE, buf,
                     new_record ? TXT_MS_NEW_RECORD : TXT_MS_RESULT_HINT,
                     APP_GREEN);
    } else if (game->status == MS_LOST) {
        snprintf(buf, sizeof(buf), TXT_MS_RESULT_TIME,
                 (unsigned long)(ms_elapsed_ms(game, now) / 1000));
        show_overlay(TXT_MS_LOST_TITLE, buf, TXT_MS_RESULT_HINT, APP_RED);
    } else {
        lv_obj_add_flag(s_overlay, LV_OBJ_FLAG_HIDDEN);
    }
}

void ms_view_render(ms_view_page_t page, const ms_game_t *game,
                    unsigned difficulty_selected,
                    const gamepad_ui_t *pad, unsigned connect_selected,
                    const uint32_t best[MS_LEVEL_COUNT],
                    bool has_game, bool new_record,
                    int battery, uint32_t now, bool connected)
{
    if (!s_screen || !game || !pad) return;
    if (battery >= 0) lv_label_set_text_fmt(s_battery, "%d%%", battery);
    else lv_label_set_text(s_battery, "");

    lv_obj_add_flag(s_page_connect, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(s_page_diff, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(s_page_game, LV_OBJ_FLAG_HIDDEN);

    bool page_changed = s_last_page != page;
    s_last_page = page;
    if (page_changed) s_draw_revision = 0;
    if (page == MS_VIEW_CONNECT) {
        lv_obj_remove_flag(s_page_connect, LV_OBJ_FLAG_HIDDEN);
        update_connect(pad, connect_selected, now);
    } else if (page == MS_VIEW_DIFFICULTY) {
        lv_obj_remove_flag(s_page_diff, LV_OBJ_FLAG_HIDDEN);
        update_difficulty(difficulty_selected, best, has_game);
    } else {
        lv_obj_remove_flag(s_page_game, LV_OBJ_FLAG_HIDDEN);
        update_game(game, now, new_record, connected);
    }
}
