/*
 * fnaf_power.h - the power system.
 *
 * Ported from the reference's PowerSystem.
 *
 * The power is stored in tenths of a percent, from 0 to 999. The usage
 * level is the plain sum of the active consumers, which means it can reach
 * 6 - the reference has no cap, and the original's expression bills 6 when
 * everything is on.
 */
#ifndef FNAF_POWER_H
#define FNAF_POWER_H

#include "fnaf_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int32_t power_tenths;
    int     power_out;
    int32_t usage_level;
    int32_t bang_count;
    int32_t night_number;
    int32_t extra_ticks;
    int32_t extra_accum;
    int64_t tick;
} fnaf_power_system;

void fnaf_power_reset(fnaf_power_system *power, int32_t night_number);

/*
 * Advance the power by one tick. Returns 1 if the power just ran out.
 *
 * The doors are billed only once their slide has settled, the lights and
 * the monitor are billed immediately.
 */
int fnaf_power_tick(fnaf_power_system *power, int camera_up,
                     int left_door_closed, int right_door_closed,
                     int left_light_on, int right_light_on);

/* The remaining power in percent, 0.0 to 99.9. */
float fnaf_power_get_power(const fnaf_power_system *power);

int32_t fnaf_power_get_usage_level(const fnaf_power_system *power);
int     fnaf_power_is_power_out(const fnaf_power_system *power);

/* Drain a number of tenths of a percent. Returns 1 if this emptied the battery. */
int fnaf_power_drain_tenths(fnaf_power_system *power, int32_t tenths);

/*
 * Account for Foxy banging on the door. The drain grows with every bang:
 * 1 %, 6 %, 11 %, 16 %, ... Returns the amount drained, in tenths.
 */
int32_t fnaf_power_foxy_door_bang(fnaf_power_system *power);

#ifdef __cplusplus
}
#endif

#endif /* FNAF_POWER_H */
