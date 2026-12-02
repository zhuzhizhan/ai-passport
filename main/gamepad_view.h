#pragma once

#include "gamepad_ui.h"
#include <stdint.h>

void gamepad_view_init(void);
void gamepad_view_activate(void);
void gamepad_view_update(const gamepad_ui_t *ui, int battery, uint32_t now_ms);
void gamepad_view_show_error(const char *message);
