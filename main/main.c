#include "app_menu_view.h"
#include "bsp_battery.h"
#include "bsp_button.h"
#include "bsp_display.h"
#include "bsp_i2c.h"
#include "gamepad_hid.h"
#include "gamepad_text.h"
#include "gamepad_ui.h"
#include "gamepad_view.h"
#include "jump_game.h"
#include "jump_store.h"
#include "jump_view.h"
#include "minesweeper.h"
#include "minesweeper_store.h"
#include "minesweeper_view.h"
#include "power_manager.h"
#include "bsp_pins.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_pm.h"
#include "esp_sleep.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

static const char *TAG = "gamepad";
#define APP_QUEUE_DEPTH 32
#define APP_TICK_MS 50

typedef enum { APP_MODE_MENU, APP_MODE_GAMEPAD, APP_MODE_MINESWEEPER, APP_MODE_JUMP } app_mode_t;
typedef enum { APP_MSG_BLE, APP_MSG_KEY } app_msg_type_t;

typedef struct {
    app_msg_type_t type;
    union {
        gamepad_event_t ble;
        struct { bsp_btn_t btn; bsp_btn_ev_t ev; } key;
    } u;
} app_msg_t;

static QueueHandle_t s_queue;
static gamepad_ui_t s_ui;
static int s_battery = -1;
static uint32_t s_battery_ms;
static portMUX_TYPE s_drop_lock = portMUX_INITIALIZER_UNLOCKED;
static unsigned s_drops;

static app_mode_t s_mode = APP_MODE_MENU;
static unsigned s_menu_selected;
static ms_game_t s_ms;
static ms_view_page_t s_ms_page = MS_VIEW_DIFFICULTY;
static unsigned s_ms_selected;
static unsigned s_ms_connect_selected;
static uint32_t s_best[MS_LEVEL_COUNT];
static bool s_ms_has_game;
static bool s_ms_new_record;
static bool s_ms_result_saved;
static bool s_ms_disconnected;

static jg_game_t s_jump;
static jump_view_page_t s_jump_page = JUMP_VIEW_CONNECT;
static unsigned s_jump_selected;
static unsigned s_jump_connect_selected;
static uint32_t s_jump_best[JG_LEVEL_COUNT];
static bool s_jump_has_run;
static bool s_jump_new_record;
static bool s_jump_result_saved;
static bool s_jump_disconnected;

static void enter_ms_connect(void);
static void enter_jump_connect(void);

static power_manager_t s_power;
static bool s_screen_off;
static bool s_standby;
static bool s_wake_swallow;

static void power_enter_screen_off(uint32_t now);
static void power_enter_standby(bool reset_timer, uint32_t now);
static void power_enter_deep_sleep(uint32_t now);
static void power_wake(uint32_t now, bool swallow_key);

static void note_drop(void)
{
    portENTER_CRITICAL(&s_drop_lock);
    ++s_drops;
    portEXIT_CRITICAL(&s_drop_lock);
}

static uint32_t now_ms(void) { return (uint32_t)(esp_timer_get_time() / 1000); }

static void pause_active_game(uint32_t now)
{
    if (s_mode == APP_MODE_MINESWEEPER && s_ms_page == MS_VIEW_GAME &&
        s_ms.status == MS_PLAYING && !s_ms.paused)
        ms_toggle_pause(&s_ms, now);
    if (s_mode == APP_MODE_JUMP && s_jump_page == JUMP_VIEW_GAME &&
        !s_jump.paused && !s_jump.completed && !s_jump.game_over)
        jg_toggle_pause(&s_jump, now);
}

static void power_enter_screen_off(uint32_t now)
{
    if (s_screen_off) return;
    pause_active_game(now);
    s_screen_off = true;
    bsp_display_backlight(0);
}

static void power_enter_standby(bool reset_timer, uint32_t now)
{
    pause_active_game(now);
    s_screen_off = true;
    s_standby = true;
    bsp_display_backlight(0);
    if (reset_timer) power_manager_force_standby(&s_power, now);
}

static void power_wake(uint32_t now, bool swallow_key)
{
    if (!s_screen_off && !s_standby) return;
    s_screen_off = false;
    s_standby = false;
    s_wake_swallow = swallow_key;
    bsp_display_backlight(100);
    power_manager_activity(&s_power, now);
}

static void power_enter_deep_sleep(uint32_t now)
{
    (void)now;
    int mv = bsp_button_read_mv();
    if (mv >= 0 && mv < BSP_BTN_MV_RELEASED_MIN) return;

    ESP_LOGI(TAG, "进入深度睡眠待机");
    bsp_display_backlight(0);

    int level = 1;
    if (bsp_button_prepare_deep_sleep(&level) != ESP_OK || level != 1)
        esp_restart();
    if (esp_deep_sleep_enable_gpio_wakeup(1ULL << BSP_BTN_GPIO,
                                          ESP_GPIO_WAKEUP_GPIO_LOW) != ESP_OK)
        esp_restart();
    (void)bsp_battery_sleep();
    (void)bsp_i2c_prepare_deep_sleep();
    if (!bsp_lvgl_lock(1000)) esp_restart();
    (void)bsp_display_prepare_deep_sleep();
    esp_deep_sleep_start();
    esp_restart();
}

static void power_tick(uint32_t now)
{
    power_action_t action = power_manager_update(&s_power, now);
    if (action == POWER_ACTION_SCREEN_OFF) {
        power_enter_screen_off(now);
    } else if (action == POWER_ACTION_STANDBY) {
        power_enter_standby(false, now);
    } else if (action == POWER_ACTION_DEEP_SLEEP) {
        power_enter_deep_sleep(now);
    }
}

static void enter_mode(app_mode_t mode)
{
    s_mode = mode;
    if (!bsp_lvgl_lock(100)) return;
    if (mode == APP_MODE_MENU) app_menu_view_activate();
    else if (mode == APP_MODE_GAMEPAD) gamepad_view_activate();
    else if (mode == APP_MODE_MINESWEEPER) ms_view_activate();
    else jump_view_activate();
    bsp_lvgl_unlock();
}

static void on_gamepad_event(const gamepad_event_t *event)
{
    app_msg_t msg = { .type = APP_MSG_BLE };
    msg.u.ble = *event;
    if (xQueueSend(s_queue, &msg, 0) != pdTRUE) note_drop();
}

static void on_key(bsp_btn_t btn, bsp_btn_ev_t ev, void *user)
{
    (void)user;
    app_msg_t msg = { .type = APP_MSG_KEY };
    msg.u.key.btn = btn;
    msg.u.key.ev = ev;
    if (xQueueSend(s_queue, &msg, 0) != pdTRUE) note_drop();
}

static void refresh(uint32_t now)
{
    if (s_screen_off) return;
    if (now - s_battery_ms >= 1000) {
        s_battery = bsp_battery_soc();
        s_battery_ms = now;
    }
    if (!bsp_lvgl_lock(100)) return;
    if (s_mode == APP_MODE_MENU) {
        app_menu_view_update(s_menu_selected, s_battery, gamepad_ui_ready(&s_ui));
    } else if (s_mode == APP_MODE_GAMEPAD) {
        gamepad_view_update(&s_ui, s_battery, now);
    } else if (s_mode == APP_MODE_MINESWEEPER) {
        bool ready = gamepad_ui_ready(&s_ui);
        if (s_ms_page == MS_VIEW_CONNECT && ready) {
            s_ms_page = MS_VIEW_DIFFICULTY;
            s_ms_selected = 0;
        } else if (s_ms_page == MS_VIEW_DIFFICULTY && !ready) {
            enter_ms_connect();
        }
        ms_view_render(s_ms_page, &s_ms, s_ms_selected, &s_ui,
                       s_ms_connect_selected, s_best, s_ms_has_game,
                       s_ms_new_record, s_battery, now, ready);
    } else {
        bool ready = gamepad_ui_ready(&s_ui);
        if (s_jump_page == JUMP_VIEW_CONNECT && ready) {
            s_jump_page = JUMP_VIEW_LEVELS;
            s_jump_selected = 0;
        } else if (s_jump_page == JUMP_VIEW_LEVELS && !ready) {
            enter_jump_connect();
        }
        jump_view_render(s_jump_page, &s_jump, s_jump_selected, &s_ui,
                         s_jump_connect_selected, s_jump_best, s_jump_has_run,
                         s_jump_new_record, s_battery, now, ready);
    }
    bsp_lvgl_unlock();
}

static int key_index(bsp_btn_t btn, bsp_btn_ev_t ev, bool *long_press)
{
    *long_press = ev == BSP_BTN_LONG;
    if (ev != BSP_BTN_CLICK && ev != BSP_BTN_LONG) return -1;
    if (btn == BSP_BTN_UP) return 0;
    if (btn == BSP_BTN_DOWN) return 1;
    if (btn == BSP_BTN_OK) return 2;
    return -1;
}

static void start_game(ms_level_t level, uint32_t now)
{
    ms_start(&s_ms, level, esp_random(), now);
    s_ms_has_game = true;
    s_ms_new_record = false;
    s_ms_result_saved = false;
    s_ms_disconnected = false;
    s_ms_page = MS_VIEW_GAME;
    s_ms_selected = 0;
}

static void resume_game(uint32_t now)
{
    if (s_ms.paused) ms_toggle_pause(&s_ms, now);
    s_ms_disconnected = false;
    s_ms_page = MS_VIEW_GAME;
    s_ms_selected = 0;
}

static void back_to_difficulty(uint32_t now)
{
    if (s_ms.status == MS_PLAYING && !s_ms.paused) ms_toggle_pause(&s_ms, now);
    s_ms_page = MS_VIEW_DIFFICULTY;
    s_ms_selected = 0;
}

static void enter_ms_connect(void)
{
    s_ms_page = MS_VIEW_CONNECT;
    s_ms_connect_selected = 0;
    s_ui.show_all = false;
    s_ui.selected = 0;
    if (!gamepad_hid_command(GP_CMD_REFRESH, NULL))
        ESP_LOGW(TAG, "scan refresh queue busy");
}

static void menu_key(int key, bool long_press, uint32_t now)
{
    if (long_press) {
        if (key == 2) power_enter_standby(true, now);
        return;
    }
    if (key == 0) {
        s_menu_selected = (s_menu_selected + 2) % 3;
    } else if (key == 1) {
        s_menu_selected = (s_menu_selected + 1) % 3;
    } else if (key == 2) {
        if (s_menu_selected == 0) {
            enter_mode(APP_MODE_GAMEPAD);
        } else if (s_menu_selected == 1) {
            if (gamepad_ui_ready(&s_ui)) {
                s_ms_page = MS_VIEW_DIFFICULTY;
                s_ms_selected = 0;
            } else {
                enter_ms_connect();
            }
            enter_mode(APP_MODE_MINESWEEPER);
        } else {
            if (gamepad_ui_ready(&s_ui)) {
                s_jump_page = JUMP_VIEW_LEVELS;
                s_jump_selected = 0;
            } else {
                enter_jump_connect();
            }
            enter_mode(APP_MODE_JUMP);
        }
    }
}

static void gamepad_key(int key, bool long_press)
{
    ui_action_t action = gamepad_ui_key(&s_ui, key, long_press);
    if (action.menu) {
        enter_mode(APP_MODE_MENU);
        return;
    }
    if (action.send && !gamepad_hid_command(action.command, &action.peer)) {
        ESP_LOGW(TAG, "BLE command queue busy");
    }
}

static unsigned difficulty_rows(void)
{
    return s_ms_has_game ? 4 : 3;
}

static void ms_key(int key, bool long_press, uint32_t now)
{
    if (long_press && key == 2) {
        if (s_ms_page == MS_VIEW_CONNECT &&
            (s_ui.link == GP_CONNECTING || s_ui.link == GP_PAIRING ||
             s_ui.link == GP_DISCOVERING)) {
            (void)gamepad_hid_command(GP_CMD_DISCONNECT, NULL);
        }
        if (s_ms_page == MS_VIEW_GAME && s_ms.status == MS_PLAYING && !s_ms.paused)
            ms_toggle_pause(&s_ms, now);
        enter_mode(APP_MODE_MENU);
        return;
    }

    if (s_ms_page == MS_VIEW_CONNECT) {
        if (long_press) return;
        if (s_ui.link == GP_CONNECTING || s_ui.link == GP_PAIRING ||
            s_ui.link == GP_DISCOVERING) return;
        unsigned indices[GAMEPAD_MAX_PEERS];
        unsigned n = gamepad_ui_visible(&s_ui, indices);
        unsigned rows = n + 2;
        if (s_ms_connect_selected >= rows) s_ms_connect_selected = rows - 1;
        if (key == 0) {
            s_ms_connect_selected = (s_ms_connect_selected + rows - 1) % rows;
        } else if (key == 1) {
            s_ms_connect_selected = (s_ms_connect_selected + 1) % rows;
        } else if (key == 2) {
            if (s_ms_connect_selected < n) {
                const gamepad_peer_t *peer =
                    &s_ui.peers[indices[s_ms_connect_selected]];
                if (!gamepad_hid_command(GP_CMD_CONNECT, peer))
                    ESP_LOGW(TAG, "connect queue busy");
            } else if (s_ms_connect_selected == n) {
                if (!gamepad_hid_command(GP_CMD_REFRESH, NULL))
                    ESP_LOGW(TAG, "refresh queue busy");
                s_ms_connect_selected = 0;
            } else {
                s_ui.show_all = !s_ui.show_all;
                s_ms_connect_selected = 0;
            }
        }
        return;
    }

    if (s_ms_page == MS_VIEW_DIFFICULTY) {
        if (!gamepad_ui_ready(&s_ui)) {
            enter_ms_connect();
            return;
        }
        unsigned rows = difficulty_rows();
        if (s_ms_selected >= rows) s_ms_selected = rows - 1;
        if (!long_press && (key == 0 || key == 1)) {
            if (key == 0) s_ms_selected = (s_ms_selected + rows - 1) % rows;
            else s_ms_selected = (s_ms_selected + 1) % rows;
        } else if (!long_press && key == 2) {
            if (s_ms_has_game && s_ms_selected == 0) {
                resume_game(now);
            } else {
                unsigned level = s_ms_selected - (s_ms_has_game ? 1 : 0);
                start_game((ms_level_t)level, now);
            }
        }
        return;
    }

    if (key == 2 && !long_press) {
        if (!gamepad_ui_ready(&s_ui)) {
            enter_ms_connect();
            return;
        }
        ms_toggle_pause(&s_ms, now);
    }
}

static void ms_tick(uint32_t now)
{
    if (s_screen_off || s_standby) return;
    if (s_mode != APP_MODE_MINESWEEPER || s_ms_page != MS_VIEW_GAME) return;

    bool ready = gamepad_ui_ready(&s_ui);
    if (!ready) {
        if (!s_ms_disconnected) {
            if (s_ms.status == MS_PLAYING && !s_ms.paused)
                ms_toggle_pause(&s_ms, now);
            s_ms_disconnected = true;
        }
        return;
    }
    s_ms_disconnected = false;

    uint32_t buttons = s_ui.decoded ? s_ui.input.buttons : 0;
    uint8_t dir = gamepad_ui_dpad(&s_ui);
    int dx = gamepad_ui_axis(&s_ui, 0, 100);
    int dy = gamepad_ui_axis(&s_ui, 1, 100);
    if (dx < -30) dir |= 8;
    else if (dx > 30) dir |= 4;
    if (dy < -30) dir |= 1;
    else if (dy > 30) dir |= 2;

    ms_action_t action = ms_input(&s_ms, buttons, dir, now);
    if (action == MS_ACTION_BACK) {
        back_to_difficulty(now);
        return;
    }

    if (s_ms.status == MS_PLAYING && s_ms.revealed == 0) {
        s_ms_result_saved = false;
        s_ms_new_record = false;
    }
    if (s_ms.status == MS_WON && !s_ms_result_saved) {
        uint32_t seconds = ms_elapsed_ms(&s_ms, now) / 1000;
        if (s_best[s_ms.level] == 0 || seconds < s_best[s_ms.level]) {
            s_best[s_ms.level] = seconds;
            s_ms_new_record = true;
            esp_err_t err = ms_store_save(s_ms.level, seconds);
            if (err != ESP_OK)
                ESP_LOGW(TAG, "best time save failed: %s", esp_err_to_name(err));
        }
        s_ms_result_saved = true;
    } else if (s_ms.status == MS_LOST) {
        s_ms_new_record = false;
        s_ms_result_saved = true;
    }
}

static void jump_start_game(uint8_t level, uint32_t now)
{
    jg_start(&s_jump, level, now);
    s_jump_has_run = true;
    s_jump_new_record = false;
    s_jump_result_saved = false;
    s_jump_disconnected = false;
    s_jump_page = JUMP_VIEW_GAME;
    s_jump_selected = 0;
}

static void jump_resume_game(uint32_t now)
{
    if (s_jump.paused) jg_toggle_pause(&s_jump, now);
    s_jump_disconnected = false;
    s_jump_page = JUMP_VIEW_GAME;
    s_jump_selected = 0;
}

static void jump_back_to_levels(uint32_t now)
{
    if (!s_jump.paused && !s_jump.completed && !s_jump.game_over)
        jg_toggle_pause(&s_jump, now);
    s_jump_page = JUMP_VIEW_LEVELS;
    s_jump_selected = 0;
}

static void enter_jump_connect(void)
{
    s_jump_page = JUMP_VIEW_CONNECT;
    s_jump_connect_selected = 0;
    s_ui.show_all = false;
    s_ui.selected = 0;
    if (!gamepad_hid_command(GP_CMD_REFRESH, NULL))
        ESP_LOGW(TAG, "jump scan refresh queue busy");
}

static void jump_key(int key, bool long_press, uint32_t now)
{
    if (long_press && key == 2) {
        if (s_jump_page == JUMP_VIEW_CONNECT &&
            (s_ui.link == GP_CONNECTING || s_ui.link == GP_PAIRING ||
             s_ui.link == GP_DISCOVERING)) {
            (void)gamepad_hid_command(GP_CMD_DISCONNECT, NULL);
        }
        if (s_jump_page == JUMP_VIEW_GAME && !s_jump.paused &&
            !s_jump.completed && !s_jump.game_over)
            jg_toggle_pause(&s_jump, now);
        enter_mode(APP_MODE_MENU);
        return;
    }

    if (s_jump_page == JUMP_VIEW_CONNECT) {
        if (long_press) return;
        if (s_ui.link == GP_CONNECTING || s_ui.link == GP_PAIRING ||
            s_ui.link == GP_DISCOVERING) return;
        unsigned indices[GAMEPAD_MAX_PEERS];
        unsigned n = gamepad_ui_visible(&s_ui, indices);
        unsigned rows = n + 2;
        if (s_jump_connect_selected >= rows) s_jump_connect_selected = rows - 1;
        if (key == 0) {
            s_jump_connect_selected = (s_jump_connect_selected + rows - 1) % rows;
        } else if (key == 1) {
            s_jump_connect_selected = (s_jump_connect_selected + 1) % rows;
        } else if (key == 2) {
            if (s_jump_connect_selected < n) {
                const gamepad_peer_t *peer =
                    &s_ui.peers[indices[s_jump_connect_selected]];
                if (!gamepad_hid_command(GP_CMD_CONNECT, peer))
                    ESP_LOGW(TAG, "jump connect queue busy");
            } else if (s_jump_connect_selected == n) {
                if (!gamepad_hid_command(GP_CMD_REFRESH, NULL))
                    ESP_LOGW(TAG, "jump refresh queue busy");
                s_jump_connect_selected = 0;
            } else {
                s_ui.show_all = !s_ui.show_all;
                s_jump_connect_selected = 0;
            }
        }
        return;
    }

    if (s_jump_page == JUMP_VIEW_LEVELS) {
        if (!gamepad_ui_ready(&s_ui)) {
            enter_jump_connect();
            return;
        }
        unsigned rows = s_jump_has_run ? 4 : 3;
        if (s_jump_selected >= rows) s_jump_selected = rows - 1;
        if (!long_press && (key == 0 || key == 1)) {
            if (key == 0) s_jump_selected = (s_jump_selected + rows - 1) % rows;
            else s_jump_selected = (s_jump_selected + 1) % rows;
        } else if (!long_press && key == 2) {
            if (s_jump_has_run && s_jump_selected == 0) {
                jump_resume_game(now);
            } else {
                unsigned level = s_jump_selected - (s_jump_has_run ? 1 : 0);
                jump_start_game((uint8_t)level, now);
            }
        }
        return;
    }

    if (key == 2 && !long_press) {
        if (!gamepad_ui_ready(&s_ui)) {
            enter_jump_connect();
            return;
        }
        jg_toggle_pause(&s_jump, now);
    }
}

static void jump_tick(uint32_t now)
{
    if (s_screen_off || s_standby) return;
    if (s_mode != APP_MODE_JUMP || s_jump_page != JUMP_VIEW_GAME) return;

    bool ready = gamepad_ui_ready(&s_ui);
    if (!ready) {
        if (!s_jump_disconnected) {
            if (!s_jump.paused && !s_jump.completed && !s_jump.game_over)
                jg_toggle_pause(&s_jump, now);
            s_jump_disconnected = true;
        }
        return;
    }
    s_jump_disconnected = false;

    uint32_t buttons = s_ui.decoded ? s_ui.input.buttons : 0;
    uint8_t dir = gamepad_ui_dpad(&s_ui);
    int dx = gamepad_ui_axis(&s_ui, 0, 100);
    if (dx < -30) dir |= 8;
    else if (dx > 30) dir |= 4;

    for (int step = 0; step < 2; ++step) {
        jg_action_t action = jg_step(&s_jump, buttons, dir,
                                     now + (uint32_t)step * 16u);
        if (action == JG_ACTION_BACK) {
            jump_back_to_levels(now);
            return;
        }
        if (s_jump.completed || s_jump.game_over) break;
    }

    if (!s_jump.completed && !s_jump.game_over && s_jump.coins == 0 &&
        s_jump.score == 0 && s_jump.lives == 3) {
        s_jump_result_saved = false;
        s_jump_new_record = false;
    }

    if (s_jump.completed && !s_jump_result_saved) {
        uint32_t seconds = jg_elapsed_ms(&s_jump, now) / 1000;
        if (s_jump_best[s_jump.level] == 0 || seconds < s_jump_best[s_jump.level]) {
            s_jump_best[s_jump.level] = seconds;
            s_jump_new_record = true;
            esp_err_t err = jg_store_save(s_jump.level, seconds);
            if (err != ESP_OK)
                ESP_LOGW(TAG, "jump best save failed: %s", esp_err_to_name(err));
        }
        s_jump_result_saved = true;
    } else if (s_jump.game_over) {
        s_jump_new_record = false;
        s_jump_result_saved = true;
    }
}

static void app_task(void *arg)
{
    (void)arg;
    for (;;) {
        app_msg_t msg;
        uint32_t tick_ms;
        if (s_standby) tick_ms = 500;
        else if (s_screen_off) tick_ms = 200;
        else if (s_mode == APP_MODE_JUMP && s_jump_page == JUMP_VIEW_GAME) tick_ms = 32;
        else tick_ms = APP_TICK_MS;
        bool got = xQueueReceive(s_queue, &msg, pdMS_TO_TICKS(tick_ms)) == pdTRUE;
        uint32_t now = now_ms();
        if (got && msg.type == APP_MSG_BLE) {
            if (msg.u.ble.type == GAMEPAD_INPUT) {
                if (s_standby) {
                    /* Controller input does not wake standby. */
                } else if (s_screen_off) {
                    power_wake(now, false);
                } else {
                    gamepad_ui_event(&s_ui, &msg.u.ble, now);
                    power_manager_activity(&s_power, now);
                }
            } else if (msg.u.ble.type != GAMEPAD_STATUS) {
                gamepad_ui_event(&s_ui, &msg.u.ble, now);
            }
        } else if (got && msg.type == APP_MSG_KEY) {
            bsp_btn_ev_t ev = msg.u.key.ev;
            if (s_standby || s_screen_off) {
                if (ev == BSP_BTN_PRESS) power_wake(now, true);
                if (ev == BSP_BTN_RELEASE) s_wake_swallow = false;
            } else if (s_wake_swallow) {
                if (ev == BSP_BTN_RELEASE) s_wake_swallow = false;
            } else {
                bool long_press = false;
                int key = key_index(msg.u.key.btn, ev, &long_press);
                if (key >= 0) {
                    power_manager_activity(&s_power, now);
                    if (s_mode == APP_MODE_MENU) menu_key(key, long_press, now);
                    else if (s_mode == APP_MODE_GAMEPAD) gamepad_key(key, long_press);
                    else if (s_mode == APP_MODE_MINESWEEPER) ms_key(key, long_press, now);
                    else jump_key(key, long_press, now);
                }
            }
        }
        power_tick(now);
        if (!s_screen_off) {
            ms_tick(now);
            jump_tick(now);
            refresh(now);
        }

        unsigned drops;
        portENTER_CRITICAL(&s_drop_lock);
        drops = s_drops;
        s_drops = 0;
        portEXIT_CRITICAL(&s_drop_lock);
        if (drops) ESP_LOGW(TAG, "%u app events dropped", drops);
    }
}

void app_main(void)
{
    ESP_LOGI(TAG, "Folo Gamepad starting");

    bsp_i2c_init();
    bsp_i2c_scan();
    if (bsp_display_init() != ESP_OK || !bsp_lvgl_init()) {
        ESP_LOGE(TAG, "display init failed");
        return;
    }
    bsp_display_backlight(100);

    esp_pm_config_t pm_config = {
        .max_freq_mhz = 160,
        .min_freq_mhz = 40,
        .light_sleep_enable = true,
    };
    esp_err_t pm_err = esp_pm_configure(&pm_config);
    if (pm_err != ESP_OK)
        ESP_LOGW(TAG, "esp_pm_configure failed: %s", esp_err_to_name(pm_err));
    power_manager_init(&s_power, now_ms());

    s_queue = xQueueCreate(APP_QUEUE_DEPTH, sizeof(app_msg_t));
    if (!s_queue) {
        ESP_LOGE(TAG, "queue allocation failed");
        return;
    }
    if (bsp_button_init(on_key, NULL) != ESP_OK) {
        ESP_LOGE(TAG, "button init failed");
        if (bsp_lvgl_lock(1000)) {
            gamepad_view_init();
            gamepad_view_show_error(TXT_ERR_BUTTON);
            bsp_lvgl_unlock();
        }
        return;
    }
    (void)bsp_battery_init();
    gamepad_ui_init(&s_ui);
    ms_start(&s_ms, MS_EASY, 1, 0);
    jg_start(&s_jump, 0, 0);

    if (!bsp_lvgl_lock(1000)) {
        ESP_LOGE(TAG, "LVGL lock failed");
        return;
    }
    app_menu_view_init();
    gamepad_view_init();
    ms_view_init();
    jump_view_init();
    bsp_lvgl_unlock();

    if (xTaskCreate(app_task, "gamepad_app", 6144, NULL, 5, NULL) != pdPASS) {
        ESP_LOGE(TAG, "app task failed");
        return;
    }

    esp_err_t err = gamepad_hid_start(on_gamepad_event);
    ms_store_load_all(s_best);
    jg_store_load_all(s_jump_best);
    if (err != ESP_OK) {
        s_mode = APP_MODE_GAMEPAD;
        if (bsp_lvgl_lock(1000)) {
            gamepad_view_activate();
            gamepad_view_show_error(TXT_ERR_BLE);
            bsp_lvgl_unlock();
        }
        ESP_LOGE(TAG, "BLE start failed: %s", esp_err_to_name(err));
        return;
    }

    enter_mode(APP_MODE_MENU);
}
