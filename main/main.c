#include "bsp_battery.h"
#include "bsp_button.h"
#include "bsp_display.h"
#include "bsp_i2c.h"
#include "gamepad_hid.h"
#include "gamepad_text.h"
#include "gamepad_ui.h"
#include "gamepad_view.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

static const char *TAG = "gamepad";
#define APP_QUEUE_DEPTH 32
#define APP_TICK_MS 50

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

static void note_drop(void)
{
    portENTER_CRITICAL(&s_drop_lock);
    ++s_drops;
    portEXIT_CRITICAL(&s_drop_lock);
}

static uint32_t now_ms(void) { return (uint32_t)(esp_timer_get_time() / 1000); }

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
    if (now - s_battery_ms >= 1000) {
        s_battery = bsp_battery_soc();
        s_battery_ms = now;
    }
    if (bsp_lvgl_lock(100)) {
        gamepad_view_update(&s_ui, s_battery, now);
        bsp_lvgl_unlock();
    }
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

static void app_task(void *arg)
{
    (void)arg;
    for (;;) {
        app_msg_t msg;
        bool got = xQueueReceive(s_queue, &msg, pdMS_TO_TICKS(APP_TICK_MS)) == pdTRUE;
        uint32_t now = now_ms();
        if (got && msg.type == APP_MSG_BLE) {
            if (msg.u.ble.type != GAMEPAD_STATUS) gamepad_ui_event(&s_ui, &msg.u.ble, now);
        } else if (got && msg.type == APP_MSG_KEY) {
            bool long_press = false;
            int key = key_index(msg.u.key.btn, msg.u.key.ev, &long_press);
            if (key >= 0) {
                ui_action_t action = gamepad_ui_key(&s_ui, key, long_press);
                if (action.send &&
                    !gamepad_hid_command(action.command, &action.peer)) {
                    ESP_LOGW(TAG, "BLE command queue busy");
                }
            }
        }
        refresh(now);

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

    if (!bsp_lvgl_lock(1000)) {
        ESP_LOGE(TAG, "LVGL lock failed");
        return;
    }
    gamepad_view_init();
    bsp_lvgl_unlock();

    if (xTaskCreate(app_task, "gamepad_app", 6144, NULL, 5, NULL) != pdPASS) {
        ESP_LOGE(TAG, "app task failed");
        return;
    }

    esp_err_t err = gamepad_hid_start(on_gamepad_event);
    if (err != ESP_OK) {
        if (bsp_lvgl_lock(1000)) {
            gamepad_view_show_error(TXT_ERR_BLE);
            bsp_lvgl_unlock();
        }
        ESP_LOGE(TAG, "BLE start failed: %s", esp_err_to_name(err));
    }
}
