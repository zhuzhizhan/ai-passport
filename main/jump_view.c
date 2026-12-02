#include "jump_view.h"
#include "app_ui.h"
#include "gamepad_text.h"
#include <stdio.h>
#include <string.h>

#define C_SKY    0x85C8F2
#define C_GROUND 0x6B4F2A
#define C_GRASS  0x3C8D40
#define C_SPIKE  0x7F8C8D
#define C_SPRING 0xE67E22
#define C_COIN   0xF1C40F
#define C_PLAYER 0xE43B2F
#define C_SKIN   0xF2C49B
#define C_SCARF  0xF1C40F
#define C_ENEMY  0x5B2C6F

static lv_obj_t *s_screen;
static lv_obj_t *s_page_connect;
static lv_obj_t *s_page_levels;
static lv_obj_t *s_page_game;
static lv_obj_t *s_battery;

static lv_obj_t *s_connect_badge_box;
static lv_obj_t *s_connect_badge_label;
static lv_obj_t *s_connect_hint;
static lv_obj_t *s_connect_status;
static lv_obj_t *s_connect_row[4];
static lv_obj_t *s_connect_name[4];
static lv_obj_t *s_connect_detail[4];

static lv_obj_t *s_level_row[4];
static lv_obj_t *s_level_name[4];
static lv_obj_t *s_level_detail[4];

static lv_obj_t *s_coins;
static lv_obj_t *s_lives;
static lv_obj_t *s_shield;
static lv_obj_t *s_time;
static lv_obj_t *s_level_label;
static lv_obj_t *s_board;
static lv_obj_t *s_overlay;
static lv_obj_t *s_overlay_title;
static lv_obj_t *s_overlay_hint;
static lv_obj_t *s_overlay_extra;

static jg_game_t s_game;
static int32_t s_cam_x;
static uint32_t s_draw_revision;
static int s_draw_level = -1;
static uint32_t s_last_seconds = UINT32_MAX;
static jump_view_page_t s_last_page = JUMP_VIEW_CONNECT;

static const char *const s_level_name_text[JG_LEVEL_COUNT] = {
    TXT_JUMP_LEVEL1, TXT_JUMP_LEVEL2, TXT_JUMP_LEVEL3,
};

static void draw_box(lv_layer_t *layer, const lv_area_t *coords,
                     int x, int y, int w, int h, uint32_t color, int radius)
{
    if (w <= 0 || h <= 0) return;
    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    dsc.bg_opa = LV_OPA_COVER;
    dsc.bg_color = lv_color_hex(color);
    dsc.radius = radius;
    lv_area_t area = {
        coords->x1 + x, coords->y1 + y,
        coords->x1 + x + w - 1, coords->y1 + y + h - 1,
    };
    lv_draw_rect(layer, &dsc, &area);
}

static void draw_world_box(lv_layer_t *layer, const lv_area_t *coords, int cam,
                           int x, int y, int w, int h, uint32_t color, int radius)
{
    draw_box(layer, coords, x - cam, y, w, h, color, radius);
}

static void draw_text(lv_layer_t *layer, const lv_area_t *coords,
                      int x, int y, int w, int h, const char *text, uint32_t color)
{
    lv_draw_label_dsc_t dsc;
    lv_draw_label_dsc_init(&dsc);
    dsc.font = &lv_font_montserrat_14;
    dsc.color = lv_color_hex(color);
    dsc.text = text;
    dsc.text_local = true;
    lv_point_t size;
    lv_text_get_size(&size, text, dsc.font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    lv_area_t area = {
        coords->x1 + x, coords->y1 + y,
        coords->x1 + x + w - 1, coords->y1 + y + h - 1,
    };
    lv_area_t target = { 0, 0, size.x - 1, size.y - 1 };
    lv_area_align(&area, &target, LV_ALIGN_CENTER, 0, 0);
    lv_draw_label(layer, &dsc, &target);
}

static void draw_flag(lv_layer_t *layer, const lv_area_t *coords, int cam,
                      int x, int y, uint32_t color, int height)
{
    draw_world_box(layer, coords, cam, x, y, 2, height, 0x7F8C8D, 0);
    draw_world_box(layer, coords, cam, x + 2, y, 8, 6, color, 1);
}

static void draw_player(lv_layer_t *layer, const lv_area_t *coords, int cam)
{
    int x = (int)(s_game.player.x >> 16) - cam;
    int y = (int)(s_game.player.y >> 16);
    draw_world_box(layer, coords, 0, x, y + 1, 8, 6, C_SKIN, 2);
    draw_world_box(layer, coords, 0, x, y + 7, 10, 7, C_PLAYER, 2);
    draw_world_box(layer, coords, 0, x, y + 7, 10, 2, C_SCARF, 0);
    draw_world_box(layer, coords, 0, x + 1, y + 13, 3, 2, 0x1F3A93, 0);
    draw_world_box(layer, coords, 0, x + 6, y + 13, 3, 2, 0x1F3A93, 0);
    int eye = s_game.player.facing_right ? x + 6 : x + 2;
    draw_world_box(layer, coords, 0, eye, y + 3, 2, 2, 0x17273E, 0);
}

static void draw_enemy(lv_layer_t *layer, const lv_area_t *coords, int cam,
                       const jg_enemy_t *e)
{
    if (!e->alive) return;
    int x = (int)(e->x >> 16) - cam;
    int y = (int)(e->y >> 16);
    draw_world_box(layer, coords, 0, x, y + 1, 8, 10, C_ENEMY, 3);
    draw_world_box(layer, coords, 0, x + 1, y + 3, 2, 2, APP_WHITE, 0);
    draw_world_box(layer, coords, 0, x + 5, y + 3, 2, 2, APP_WHITE, 0);
    draw_world_box(layer, coords, 0, x + 1, y + 3, 1, 1, 0x17273E, 0);
    draw_world_box(layer, coords, 0, x + 5, y + 3, 1, 1, 0x17273E, 0);
}

static void draw_tile(lv_layer_t *layer, const lv_area_t *coords,
                      int cam, int tx, int ty, uint8_t tile)
{
    int x = tx * JG_TILE - cam;
    int y = ty * JG_TILE;
    switch (tile) {
    case JG_SOLID:
        draw_world_box(layer, coords, 0, x, y, JG_TILE, JG_TILE, C_GROUND, 1);
        draw_world_box(layer, coords, 0, x, y, JG_TILE, 4, C_GRASS, 0);
        break;
    case JG_PLATFORM:
        draw_world_box(layer, coords, 0, x, y, JG_TILE, JG_TILE, C_GRASS, 2);
        draw_world_box(layer, coords, 0, x + 2, y + 2, JG_TILE - 4, 3, 0x6FCF5B, 1);
        break;
    case JG_COIN:
        draw_world_box(layer, coords, 0, x + 4, y + 4, 8, 8, C_COIN, LV_RADIUS_CIRCLE);
        draw_world_box(layer, coords, 0, x + 6, y + 5, 2, 2, APP_WHITE, 0);
        break;
    case JG_SPRING:
        draw_world_box(layer, coords, 0, x + 1, y + 10, 14, 6, 0x8E5A2B, 1);
        draw_world_box(layer, coords, 0, x + 1, y + 7, 14, 4, C_SPRING, 1);
        break;
    case JG_CHECKPOINT:
        draw_flag(layer, coords, cam, x + 4, y + 3, 0x3498DB, 12);
        break;
    case JG_GOAL:
        draw_flag(layer, coords, cam, x + 5, y, 0xE67E22, 16);
        break;
    case JG_SPIKE:
        draw_world_box(layer, coords, 0, x + 1, y + 10, 6, 6, C_SPIKE, 0);
        draw_world_box(layer, coords, 0, x + 9, y + 10, 6, 6, C_SPIKE, 0);
        break;
    case JG_BRICK:
        draw_world_box(layer, coords, 0, x, y, JG_TILE, JG_TILE, 0xB5651D, 1);
        draw_world_box(layer, coords, 0, x, y + 7, JG_TILE, 2, 0x8A4A16, 0);
        draw_world_box(layer, coords, 0, x + 7, y, 2, 7, 0x8A4A16, 0);
        draw_world_box(layer, coords, 0, x + 4, y + 9, 2, 7, 0x8A4A16, 0);
        break;
    case JG_ITEM_BLOCK:
        draw_world_box(layer, coords, 0, x + 1, y + 1, 14, 14, C_COIN, 3);
        draw_world_box(layer, coords, 0, x + 2, y + 2, 12, 2, 0xFFF1A8, 1);
        draw_text(layer, coords, x, y, JG_TILE, JG_TILE, "?", 0x7A4F00);
        break;
    case JG_USED_BLOCK:
        draw_world_box(layer, coords, 0, x + 1, y + 1, 14, 14, 0x7F8C8D, 3);
        draw_world_box(layer, coords, 0, x + 2, y + 2, 12, 2, 0xAAB7B8, 1);
        break;
    case JG_PIPE:
        draw_world_box(layer, coords, 0, x, y, JG_TILE, JG_TILE, 0x2ECC71, 1);
        draw_world_box(layer, coords, 0, x, y, JG_TILE, 3, 0x27AE60, 0);
        draw_world_box(layer, coords, 0, x + 2, y + 3, 3, JG_TILE - 3, 0x27AE60, 0);
        break;
    default:
        break;
    }
}

static void board_draw(lv_event_t *event)
{
    lv_layer_t *layer = lv_event_get_layer(event);
    lv_obj_t *obj = lv_event_get_target(event);
    lv_area_t coords;
    lv_obj_get_coords(obj, &coords);

    int first_tx = s_cam_x / JG_TILE;
    int last_tx = (s_cam_x + 239) / JG_TILE;
    if (first_tx < 0) first_tx = 0;
    if (last_tx >= s_game.width) last_tx = s_game.width - 1;

    for (int i = 0; i < 3; ++i) {
        int cloud_x = 40 + i * 190 - (s_cam_x / 3);
        cloud_x %= 900;
        draw_world_box(layer, &coords, 0, cloud_x, 22 + (i % 2) * 20, 28, 8,
                       0xEAF6FF, 4);
    }

    for (int ty = 0; ty < s_game.height; ++ty) {
        for (int tx = first_tx; tx <= last_tx; ++tx) {
            uint8_t tile = s_game.tiles[(size_t)ty * s_game.width + tx];
            draw_tile(layer, &coords, s_cam_x, tx, ty, tile);
        }
    }

    for (uint8_t i = 0; i < s_game.mover_count; ++i) {
        const jg_mover_t *m = &s_game.movers[i];
        int x = (int)(m->x >> 16) - s_cam_x;
        int y = (int)(m->y >> 16);
        draw_world_box(layer, &coords, 0, x, y, JG_MOVER_W, JG_MOVER_H, 0x5D6D7E, 3);
        draw_world_box(layer, &coords, 0, x + 2, y + 2, JG_MOVER_W - 4, 3, 0x85929E, 1);
    }
    for (uint8_t i = 0; i < s_game.item_count; ++i) {
        const jg_item_t *item = &s_game.items[i];
        if (!item->active) continue;
        int x = (int)(item->x >> 16) - s_cam_x;
        int y = (int)(item->y >> 16);
        draw_world_box(layer, &coords, 0, x, y, JG_ITEM_SIZE, JG_ITEM_SIZE,
                       C_COIN, LV_RADIUS_CIRCLE);
        draw_world_box(layer, &coords, 0, x + 2, y + 2, 3, 3, APP_WHITE, 0);
    }
    for (uint8_t i = 0; i < s_game.enemy_count; ++i)
        draw_enemy(layer, &coords, s_cam_x, &s_game.enemies[i]);
    draw_player(layer, &coords, s_cam_x);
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

static void build_levels_page(void)
{
    s_page_levels = app_ui_box(s_screen, 0, 0, 240, 320, APP_BG, 0);
    lv_obj_add_flag(s_page_levels, LV_OBJ_FLAG_HIDDEN);
    app_ui_header(s_page_levels, TXT_JUMP_SELECT, TXT_BADGE_CONFIRM,
                  APP_BLUE, NULL, NULL);

    for (int i = 0; i < 4; ++i) {
        s_level_row[i] = app_ui_box(s_page_levels, 14, 64 + i * 52,
                                    212, 48, APP_WHITE, 7);
        s_level_name[i] = app_ui_text(s_level_row[i], "", &gamepad_cjk_20,
                                      APP_INK, 8, 2, 196);
        s_level_detail[i] = app_ui_text(s_level_row[i], "", &gamepad_cjk_16,
                                        APP_MUTED, 8, 24, 196);
    }
    app_ui_footer(s_page_levels, TXT_JUMP_LEVEL_FOOTER, TXT_JUMP_LEVEL_FOOTER2);
}

static void build_game_page(void)
{
    s_page_game = app_ui_box(s_screen, 0, 0, 240, 320, APP_BG, 0);
    lv_obj_add_flag(s_page_game, LV_OBJ_FLAG_HIDDEN);

    s_coins = app_ui_text(s_page_game, "", &gamepad_cjk_16, APP_INK, 8, 4, 80);
    s_lives = app_ui_text(s_page_game, "", &gamepad_cjk_16, APP_INK, 88, 4, 80);
    s_shield = app_ui_text(s_page_game, "", &gamepad_cjk_16, C_COIN, 178, 4, 24);
    s_time = app_ui_text(s_page_game, "", &gamepad_cjk_16, APP_INK, 8, 22, 120);
    s_level_label = app_ui_text(s_page_game, "", &gamepad_cjk_16, APP_MUTED,
                                132, 22, 72);

    s_board = app_ui_box(s_page_game, 0, 40, 240, 240, C_SKY, 0);
    lv_obj_add_event_cb(s_board, board_draw, LV_EVENT_DRAW_MAIN, NULL);

    s_overlay = app_ui_box(s_page_game, 20, 80, 200, 150, APP_WHITE, 8);
    lv_obj_set_style_border_width(s_overlay, 2, 0);
    lv_obj_set_style_border_color(s_overlay, lv_color_hex(APP_LINE), 0);
    s_overlay_title = app_ui_text(s_overlay, "", &gamepad_cjk_20, APP_INK,
                                  0, 0, 200);
    lv_obj_set_style_text_align(s_overlay_title, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(s_overlay_title, LV_ALIGN_TOP_MID, 0, 10);
    s_overlay_hint = app_ui_text_wrap(s_overlay, "", &gamepad_cjk_16, APP_MUTED,
                                      0, 0, 184);
    lv_obj_set_style_text_align(s_overlay_hint, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(s_overlay_hint, LV_ALIGN_TOP_MID, 0, 40);
    s_overlay_extra = app_ui_text_wrap(s_overlay, "", &gamepad_cjk_16, APP_MUTED,
                                       0, 0, 184);
    lv_obj_set_style_text_align(s_overlay_extra, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(s_overlay_extra, LV_ALIGN_TOP_MID, 0, 110);

    app_ui_footer(s_page_game, TXT_JUMP_FOOTER_GAME, TXT_JUMP_FOOTER_GAME2);
}

void jump_view_init(void)
{
    s_screen = app_ui_screen_create();
    build_connect_page();
    build_levels_page();
    build_game_page();
    s_battery = app_ui_battery(s_screen);
    jg_start(&s_game, 0, 1);
}

void jump_view_activate(void)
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

static void update_levels(unsigned selected, const uint32_t best[JG_LEVEL_COUNT],
                          bool has_run)
{
    const unsigned count = has_run ? 4 : 3;
    if (selected >= count) selected = count - 1;

    for (int slot = 0; slot < 4; ++slot) {
        if ((unsigned)slot >= count) {
            lv_obj_add_flag(s_level_row[slot], LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        lv_obj_remove_flag(s_level_row[slot], LV_OBJ_FLAG_HIDDEN);
        bool focus = (unsigned)slot == selected;
        lv_obj_set_style_bg_color(s_level_row[slot],
                                  lv_color_hex(focus ? APP_BLUE : APP_WHITE), 0);

        char detail[64];
        if (has_run && slot == 0) {
            lv_label_set_text(s_level_name[slot], TXT_JUMP_RESUME);
            lv_label_set_text(s_level_detail[slot], TXT_JUMP_RESUME_DETAIL);
        } else {
            int level = slot - (has_run ? 1 : 0);
            char best_text[32];
            if (best[level]) snprintf(best_text, sizeof(best_text), TXT_JUMP_BEST,
                                      (unsigned long)best[level]);
            else snprintf(best_text, sizeof(best_text), "%s", TXT_JUMP_NO_BEST);
            snprintf(detail, sizeof(detail), "%s", best_text);
            lv_label_set_text(s_level_name[slot], s_level_name_text[level]);
            lv_label_set_text(s_level_detail[slot], detail);
        }
        app_ui_set_text_color(s_level_name[slot], focus ? APP_WHITE : APP_INK);
        app_ui_set_text_color(s_level_detail[slot], focus ? APP_WHITE : APP_MUTED);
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

static void update_game(const jg_game_t *game, uint32_t now, bool new_record,
                        bool connected)
{
    char buf[96];
    snprintf(buf, sizeof(buf), TXT_JUMP_COINS, (unsigned)game->coins);
    lv_label_set_text(s_coins, buf);
    snprintf(buf, sizeof(buf), TXT_JUMP_LIVES, (unsigned)game->lives);
    lv_label_set_text(s_lives, buf);
    lv_label_set_text(s_shield, game->shield ? TXT_JUMP_SHIELD : "");
    uint32_t seconds = jg_elapsed_ms(game, now) / 1000;
    if (seconds != s_last_seconds) {
        snprintf(buf, sizeof(buf), TXT_JUMP_TIME, (unsigned long)seconds);
        lv_label_set_text(s_time, buf);
        s_last_seconds = seconds;
    }
    lv_label_set_text(s_level_label, s_level_name_text[game->level]);

    int cam = (int)(game->player.x >> 16) + JG_PLAYER_W / 2 - 120;
    int max_cam = game->width * JG_TILE - 240;
    if (cam < 0) cam = 0;
    if (cam > max_cam) cam = max_cam;
    s_cam_x = cam;

    s_game = *game;
    if (game->revision != s_draw_revision || game->level != s_draw_level) {
        s_draw_revision = game->revision;
        s_draw_level = game->level;
        lv_obj_invalidate(s_board);
    }

    if (!connected) {
        show_overlay(TXT_JUMP_DISCONNECTED, TXT_MS_DISCONNECTED_HINT,
                     TXT_MS_DISCONNECTED_FOOTER, APP_RED);
    } else if (game->paused) {
        show_overlay(TXT_JUMP_PAUSED, TXT_JUMP_PAUSED_HINT, NULL, APP_BLUE);
    } else if (game->completed) {
        char result[40];
        snprintf(result, sizeof(result), TXT_JUMP_RESULT_TIME,
                 (unsigned long)(jg_elapsed_ms(game, now) / 1000));
        char score[48];
        snprintf(score, sizeof(score), TXT_JUMP_RESULT_COINS,
                 (unsigned)game->coins, (unsigned)game->score);
        char hint[96];
        snprintf(hint, sizeof(hint), "%s\n%s", result, score);
        show_overlay(TXT_JUMP_CLEAR, hint,
                     new_record ? TXT_JUMP_NEW_RECORD : TXT_JUMP_RESULT_HINT,
                     APP_GREEN);
    } else if (game->game_over) {
        show_overlay(TXT_JUMP_GAME_OVER, TXT_JUMP_GAMEOVER_HINT, NULL, APP_RED);
    } else {
        lv_obj_add_flag(s_overlay, LV_OBJ_FLAG_HIDDEN);
    }
}

void jump_view_render(jump_view_page_t page, const jg_game_t *game,
                      unsigned level_selected,
                      const gamepad_ui_t *pad, unsigned connect_selected,
                      const uint32_t best[JG_LEVEL_COUNT],
                      bool has_run, bool new_record,
                      int battery, uint32_t now, bool connected)
{
    if (!s_screen || !game || !pad) return;
    if (battery >= 0) lv_label_set_text_fmt(s_battery, "%d%%", battery);
    else lv_label_set_text(s_battery, "");

    lv_obj_add_flag(s_page_connect, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(s_page_levels, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(s_page_game, LV_OBJ_FLAG_HIDDEN);

    bool page_changed = s_last_page != page;
    s_last_page = page;
    if (page_changed) s_draw_revision = 0;

    if (page == JUMP_VIEW_CONNECT) {
        lv_obj_remove_flag(s_page_connect, LV_OBJ_FLAG_HIDDEN);
        update_connect(pad, connect_selected, now);
    } else if (page == JUMP_VIEW_LEVELS) {
        lv_obj_remove_flag(s_page_levels, LV_OBJ_FLAG_HIDDEN);
        update_levels(level_selected, best, has_run);
    } else {
        lv_obj_remove_flag(s_page_game, LV_OBJ_FLAG_HIDDEN);
        update_game(game, now, new_record, connected);
    }
}
