/*
 * fnaf_power.c - the power system.
 *
 * Ported from the reference's PowerSystem.cpp.
 */
#include "include/fnaf_power.h"

#include <stdint.h>

void fnaf_power_reset(fnaf_power_system *power, int32_t night_number) {
    int32_t interval_sec = 0;

    power->power_tenths = FNAF_POWER_START_TENTHS;
    power->power_out = 0;
    power->usage_level = 1;
    power->bang_count = 0;
    power->night_number = night_number;
    power->extra_accum = 0;
    power->tick = 0;

    /*
     * The extra drain: one tenth of a percent every few seconds, so that
     * the later nights run out of power sooner.
     */
    switch (night_number) {
    case 2:  interval_sec = 6; break;
    case 3:  interval_sec = 5; break;
    case 4:  interval_sec = 4; break;
    default: interval_sec = (night_number >= 5) ? 3 : 0; break;
    }
    if (night_number < 2) {
        interval_sec = 0;
    }
    power->extra_ticks = interval_sec * 60;
}

static void fnaf_power_calculate_usage(fnaf_power_system *power, int camera_up,
                                       int left_door_closed, int right_door_closed,
                                       int left_light_on, int right_light_on) {
    int32_t usage = 1;

    if (camera_up) {
        usage++;
    }
    if (left_door_closed) {
        usage++;
    }
    if (right_door_closed) {
        usage++;
    }
    if (left_light_on) {
        usage++;
    }
    if (right_light_on) {
        usage++;
    }
    power->usage_level = usage;
}

int fnaf_power_tick(fnaf_power_system *power, int camera_up,
                    int left_door_closed, int right_door_closed,
                    int left_light_on, int right_light_on) {
    if (power->power_out) {
        return 0;
    }

    fnaf_power_calculate_usage(power, camera_up, left_door_closed, right_door_closed,
                               left_light_on, right_light_on);

    power->tick++;
    if ((power->tick % 60) == 0) {
        power->power_tenths -= power->usage_level;
    }

    if (power->extra_ticks > 0) {
        power->extra_accum++;
        if (power->extra_accum >= power->extra_ticks) {
            power->extra_accum = 0;
            power->power_tenths -= 1;
        }
    }

    if (power->power_tenths <= 0) {
        power->power_tenths = 0;
        power->power_out = 1;
        return 1;
    }
    return 0;
}

float fnaf_power_get_power(const fnaf_power_system *power) {
    return (float)power->power_tenths / 10.0f;
}

int32_t fnaf_power_get_usage_level(const fnaf_power_system *power) {
    return power->usage_level;
}

int fnaf_power_is_power_out(const fnaf_power_system *power) {
    return power->power_out;
}

int fnaf_power_drain_tenths(fnaf_power_system *power, int32_t tenths) {
    power->power_tenths -= tenths;

    if (power->power_tenths <= 0) {
        power->power_tenths = 0;
        power->power_out = 1;
        return 1;
    }
    return 0;
}

int32_t fnaf_power_foxy_door_bang(fnaf_power_system *power) {
    int32_t drain = FNAF_FOXY_BANG_BASE_TENTHS +
                    FNAF_FOXY_BANG_SCALE_TENTHS * power->bang_count;

    power->bang_count++;
    fnaf_power_drain_tenths(power, drain);
    return drain;
}
