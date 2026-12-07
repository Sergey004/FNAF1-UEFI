/*
 * fnaf_night_config.c - the per-night configuration.
 *
 * Ported from the reference's NightConfig.cpp.
 */
#include "include/fnaf_night_config.h"

#include <stddef.h>
#include <stdint.h>

static const fnaf_night_config g_nights[7] = {
    { 1, { 0,  0,  0,  0 }, 0 }, /* Night 1 */
    { 2, { 0,  3,  1,  1 }, 0 }, /* Night 2 */
    { 3, { 1,  0,  5,  2 }, 0 }, /* Night 3 */
    { 4, { 1,  2,  4,  6 }, 1 }, /* Night 4: Freddy = 1 + Random(2) */
    { 5, { 3,  5,  7,  5 }, 0 }, /* Night 5 */
    { 6, { 4, 10, 12,  6 }, 0 }, /* Night 6 */
    { 7, {20, 20, 20, 20 }, 0 }  /* Night 7 (custom in the original) */
};

static const fnaf_ai_hour_delta g_hour_deltas[3] = {
    { 2, { 0, 1, 0, 0 } },
    { 3, { 0, 1, 1, 1 } },
    { 4, { 0, 1, 1, 1 } }
};

const fnaf_night_config *fnaf_night_config_get(int32_t night_number) {
    int i;

    for (i = 0; i < 7; i++) {
        if (g_nights[i].night_number == night_number) {
            return &g_nights[i];
        }
    }
    return NULL;
}

const fnaf_ai_hour_delta *fnaf_night_config_hour_deltas(int32_t *count) {
    if (count != NULL) {
        *count = 3;
    }
    return g_hour_deltas;
}

void fnaf_night_config_apply_hour_delta(int8_t levels[4], int32_t hour) {
    int32_t count = 0;
    const fnaf_ai_hour_delta *deltas = fnaf_night_config_hour_deltas(&count);
    int32_t i;
    int     j;

    for (i = 0; i < count; i++) {
        if (deltas[i].hour != hour) {
            continue;
        }
        for (j = 0; j < 4; j++) {
            int32_t value = (int32_t)levels[j] + (int32_t)deltas[i].delta[j];

            if (value < FNAF_AI_LEVEL_MIN) {
                value = FNAF_AI_LEVEL_MIN;
            }
            if (value > FNAF_AI_LEVEL_MAX) {
                value = FNAF_AI_LEVEL_MAX;
            }
            levels[j] = (int8_t)value;
        }
    }
}
