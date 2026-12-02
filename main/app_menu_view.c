#include "app_menu_view.h"
#include "app_ui.h"
#include "gamepad_text.h"

static lv_obj_t *s_screen;
static lv_obj_t *s_cards[3];
static lv_obj_t *s_labels[3];
static lv_obj_t *s_status;
static lv_obj_t *s_battery;

void app_menu_view_init(void)
{
    s_screen = app_ui_screen_create();
    app_ui_text(s_screen, "FoloToy", &gamepad_cjk_20, APP_INK, 16, 12, 140);
    s_battery = app_ui_battery(s_screen);

    static const char *const names[3] = {
        TXT_MENU_GAMEPAD, TXT_MENU_MINESWEEPER, TXT_JUMP_MENU,
    };
    for (int i = 0; i < 3; ++i) {
        s_cards[i] = app_ui_box(s_screen, 20, 60 + i * 64, 200, 56,
                                APP_WHITE, 8);
        s_labels[i] = app_ui_text(s_cards[i], names[i], &gamepad_cjk_20,
                                  APP_INK, 0, 0, 200);
        lv_obj_set_style_text_align(s_labels[i], LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_center(s_labels[i]);
    }

    s_status = app_ui_text(s_screen, TXT_MENU_DISCONNECTED, &gamepad_cjk_16,
                           APP_MUTED, 20, 252, 200);
    lv_obj_set_style_text_align(s_status, LV_TEXT_ALIGN_CENTER, 0);
    app_ui_footer(s_screen, TXT_MENU_FOOTER, TXT_MENU_STANDBY);
}

void app_menu_view_activate(void)
{
    if (s_screen) lv_screen_load(s_screen);
}

void app_menu_view_update(int selected, int battery, bool gamepad_ready)
{
    if (!s_screen) return;
    if (battery >= 0) lv_label_set_text_fmt(s_battery, "%d%%", battery);
    else lv_label_set_text(s_battery, "");

    for (int i = 0; i < 3; ++i) {
        bool focus = i == selected;
        lv_obj_set_style_bg_color(s_cards[i],
                                  lv_color_hex(focus ? APP_BLUE : APP_WHITE), 0);
        app_ui_set_text_color(s_labels[i], focus ? APP_WHITE : APP_INK);
    }
    lv_label_set_text(s_status,
                      gamepad_ready ? TXT_MENU_CONNECTED : TXT_MENU_DISCONNECTED);
    app_ui_set_text_color(s_status, gamepad_ready ? APP_GREEN : APP_MUTED);
}
