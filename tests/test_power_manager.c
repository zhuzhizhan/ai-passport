#include "power_manager.h"
#include <assert.h>
#include <stdio.h>

static void test_timeouts(void)
{
    power_manager_t pm;
    power_manager_init(&pm, 0);
    assert(power_manager_update(&pm, 29999) == POWER_ACTION_NONE);
    assert(power_manager_update(&pm, 30000) == POWER_ACTION_SCREEN_OFF);
    assert(power_manager_update(&pm, 119999) == POWER_ACTION_NONE);
    assert(power_manager_update(&pm, 120000) == POWER_ACTION_STANDBY);
    assert(power_manager_update(&pm, 599999) == POWER_ACTION_NONE);
    assert(power_manager_update(&pm, 600000) == POWER_ACTION_DEEP_SLEEP);
}

static void test_activity_resets(void)
{
    power_manager_t pm;
    power_manager_init(&pm, 0);
    power_manager_activity(&pm, 5000);
    assert(power_manager_update(&pm, 34999) == POWER_ACTION_NONE);
    assert(power_manager_update(&pm, 35000) == POWER_ACTION_SCREEN_OFF);
    power_manager_force_standby(&pm, 100000);
    assert(pm.state == POWER_STANDBY);
    assert(power_manager_update(&pm, 699999) == POWER_ACTION_NONE);
    assert(power_manager_update(&pm, 700000) == POWER_ACTION_DEEP_SLEEP);
}

int main(void)
{
    test_timeouts();
    test_activity_resets();
    puts("Power manager tests passed");
    return 0;
}
