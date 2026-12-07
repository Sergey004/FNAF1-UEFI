/*
 * fnaf_night_config.h - the per-night configuration.
 *
 * Ported from the reference's NightConfig.
 *
 * The starting levels are in the order Freddy, Bonnie, Chica, Foxy. Night 6
 * is 4/10/12/6 and not 20/20/20/20.
 */
#ifndef FNAF_NIGHT_CONFIG_H
#define FNAF_NIGHT_CONFIG_H

#include "fnaf_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The configuration of the given night, or NULL if the night is unknown. */
const fnaf_night_config *fnaf_night_config_get(int32_t night_number);

/* The hourly AI deltas: 2 AM, 3 AM and 4 AM. */
const fnaf_ai_hour_delta *fnaf_night_config_hour_deltas(int32_t *count);

/*
 * Apply the deltas of every hour between `from_hour` and `to_hour`
 * (inclusive) to the levels. The levels are clamped to [0, 20].
 */
void fnaf_night_config_apply_hour_delta(int8_t levels[4], int32_t hour);

#ifdef __cplusplus
}
#endif

#endif /* FNAF_NIGHT_CONFIG_H */
