#include "power_manager.h"

void power_manager_init(power_manager_t *pm, uint32_t now)
{
    if (!pm) return;
    pm->state = POWER_ACTIVE;
    pm->active_since = now;
    pm->state_since = now;
}

void power_manager_activity(power_manager_t *pm, uint32_t now)
{
    if (!pm) return;
    pm->state = POWER_ACTIVE;
    pm->active_since = now;
    pm->state_since = now;
}

void power_manager_force_standby(power_manager_t *pm, uint32_t now)
{
    if (!pm) return;
    pm->state = POWER_STANDBY;
    pm->active_since = now;
    pm->state_since = now;
}

power_action_t power_manager_update(power_manager_t *pm, uint32_t now)
{
    if (!pm) return POWER_ACTION_NONE;

    if (pm->state == POWER_STANDBY) {
        if (now - pm->active_since >= POWER_DEEP_SLEEP_MS)
            return POWER_ACTION_DEEP_SLEEP;
        return POWER_ACTION_NONE;
    }

    if (pm->state == POWER_SCREEN_OFF) {
        if (now - pm->active_since >= POWER_STANDBY_MS) {
            pm->state = POWER_STANDBY;
            pm->state_since = now;
            return POWER_ACTION_STANDBY;
        }
        return POWER_ACTION_NONE;
    }

    if (now - pm->active_since >= POWER_SCREEN_OFF_MS) {
        pm->state = POWER_SCREEN_OFF;
        pm->state_since = now;
        return POWER_ACTION_SCREEN_OFF;
    }
    return POWER_ACTION_NONE;
}
