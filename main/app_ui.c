#include "app_ui.h"

lv_obj_t *app_ui_screen_create(void)
{
    lv_obj_t *screen = lv_obj_create(NULL);
    lv_obj_remove_style_all(screen);
    lv_obj_set_style_bg_color(screen, lv_color_hex(APP_BG), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    return screen;
}

lv_obj_t *app_ui_box(lv_obj_t *parent, int x, int y, int w, int h,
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

lv_obj_t *app_ui_text(lv_obj_t *parent, const char *value, const lv_font_t *font,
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

lv_obj_t *app_ui_text_wrap(lv_obj_t *parent, const char *value, const lv_font_t *font,
                           uint32_t color, int x, int y, int width)
{
    lv_obj_t *label = app_ui_text(parent, value, font, color, x, y, width);
    lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_WRAP);
    return label;
}

void app_ui_set_text_color(lv_obj_t *label, uint32_t color)
{
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
}

lv_obj_t *app_ui_header(lv_obj_t *page, const char *title, const char *badge,
                        uint32_t color, lv_obj_t **badge_box, lv_obj_t **badge_label)
{
    lv_obj_t *title_label = app_ui_text(page, title, &gamepad_cjk_20, APP_INK, 16, 10, 120);
    lv_obj_t *box = app_ui_box(page, 150, 10, 52, 24, color, 7);
    lv_obj_t *label = app_ui_text(box, badge, &gamepad_cjk_16, APP_WHITE,
                                  0, 0, 52);
    lv_obj_center(label);
    if (badge_box) *badge_box = box;
    if (badge_label) *badge_label = label;
    return title_label;
}

void app_ui_footer(lv_obj_t *page, const char *line1, const char *line2)
{
    app_ui_box(page, 16, 280, 208, 1, APP_LINE, 0);
    lv_obj_t *a = app_ui_text(page, line1, &gamepad_cjk_16, APP_INK, 16, 284, 208);
    lv_obj_set_style_text_align(a, LV_TEXT_ALIGN_CENTER, 0);
    if (line2) {
        lv_obj_t *b = app_ui_text(page, line2, &gamepad_cjk_16, APP_MUTED,
                                  16, 302, 208);
        lv_obj_set_style_text_align(b, LV_TEXT_ALIGN_CENTER, 0);
    }
}

lv_obj_t *app_ui_battery(lv_obj_t *screen)
{
    lv_obj_t *label = app_ui_text(screen, "", &gamepad_cjk_16, APP_MUTED,
                                  206, 10, 28);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_RIGHT, 0);
    return label;
}
