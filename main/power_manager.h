#pragma once

#include <stdbool.h>
#include <stdint.h>

#define POWER_SCREEN_OFF_MS 30000u
#define POWER_STANDBY_MS 120000u
#define POWER_DEEP_SLEEP_MS 600000u

typedef enum {
    POWER_ACTIVE = 0,
    POWER_SCREEN_OFF,
    POWER_STANDBY,
} power_state_t;

typedef enum {
    POWER_ACTION_NONE = 0,
    POWER_ACTION_SCREEN_OFF,
    POWER_ACTION_STANDBY,
    POWER_ACTION_DEEP_SLEEP,
} power_action_t;

typedef struct {
    power_state_t state;
    uint32_t active_since;
    uint32_t state_since;
} power_manager_t;

void power_manager_init(power_manager_t *pm, uint32_t now);
void power_manager_activity(power_manager_t *pm, uint32_t now);
void power_manager_force_standby(power_manager_t *pm, uint32_t now);
power_action_t power_manager_update(power_manager_t *pm, uint32_t now);
