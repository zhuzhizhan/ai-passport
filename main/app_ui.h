#pragma once

#include "lvgl.h"
#include <stdint.h>

#define APP_BG    0xF3F6FA
#define APP_INK   0x17273E
#define APP_MUTED 0x586B83
#define APP_BLUE  0x1B5BDD
#define APP_PALE  0xDEEAFC
#define APP_LINE  0xD1DCE9
#define APP_GREEN 0x00775A
#define APP_RED   0xB1312A
#define APP_WHITE 0xFFFFFF

LV_FONT_DECLARE(gamepad_cjk_16);
LV_FONT_DECLARE(gamepad_cjk_20);
LV_FONT_DECLARE(gamepad_cjk_24);

lv_obj_t *app_ui_screen_create(void);
lv_obj_t *app_ui_box(lv_obj_t *parent, int x, int y, int w, int h,
                     uint32_t color, int radius);
lv_obj_t *app_ui_text(lv_obj_t *parent, const char *value, const lv_font_t *font,
                      uint32_t color, int x, int y, int width);
lv_obj_t *app_ui_text_wrap(lv_obj_t *parent, const char *value, const lv_font_t *font,
                           uint32_t color, int x, int y, int width);
void app_ui_set_text_color(lv_obj_t *label, uint32_t color);
lv_obj_t *app_ui_header(lv_obj_t *page, const char *title, const char *badge,
                        uint32_t color, lv_obj_t **badge_box, lv_obj_t **badge_label);
void app_ui_footer(lv_obj_t *page, const char *line1, const char *line2);
lv_obj_t *app_ui_battery(lv_obj_t *screen);
