#pragma once

#include <stdbool.h>

void app_menu_view_init(void);
void app_menu_view_activate(void);
void app_menu_view_update(int selected, int battery, bool gamepad_ready);
