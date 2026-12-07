/*
 * fnaf_timer.c - the night timer.
 *
 * Ported from the reference's GameTimer.cpp.
 */
#include "include/fnaf_timer.h"

#include <stdint.h>

static const char *const g_hour_strings[7] = {
    "12 AM",
    "1 AM",
    "2 AM",
    "3 AM",
    "4 AM",
    "5 AM",
    "6 AM"
};

void fnaf_timer_reset(fnaf_game_timer *timer) {
    timer->elapsed_seconds = 0.0;
    timer->current_hour = 0;
    timer->tick_counter = 0;
}

int fnaf_timer_tick(fnaf_game_timer *timer) {
    static const int64_t k_hour_edges[7] = {
        FNAF_HOUR_EDGE_0, FNAF_HOUR_EDGE_1, FNAF_HOUR_EDGE_2, FNAF_HOUR_EDGE_3,
        FNAF_HOUR_EDGE_4, FNAF_HOUR_EDGE_5, FNAF_HOUR_EDGE_6
    };
    int32_t new_hour;
    int     hour_changed;

    if (timer->current_hour >= 6) {
        return 0;
    }

    timer->elapsed_seconds += FNAF_TICK_INTERVAL_SEC;
    timer->tick_counter++;

    new_hour = 0;
    while ((new_hour < 6) && (timer->tick_counter >= k_hour_edges[new_hour + 1])) {
        new_hour++;
    }

    hour_changed = (new_hour != timer->current_hour);
    timer->current_hour = new_hour;

    return hour_changed;
}

int32_t fnaf_timer_get_hour(const fnaf_game_timer *timer) {
    return timer->current_hour;
}

double fnaf_timer_get_elapsed_seconds(const fnaf_game_timer *timer) {
    return timer->elapsed_seconds;
}

double fnaf_timer_get_remaining_seconds(const fnaf_game_timer *timer) {
    double remaining = FNAF_NIGHT_DURATION_SEC - timer->elapsed_seconds;

    return (remaining < 0.0) ? 0.0 : remaining;
}

float fnaf_timer_get_progress(const fnaf_game_timer *timer) {
    float progress = (float)(timer->elapsed_seconds / FNAF_NIGHT_DURATION_SEC);

    if (progress > 1.0f) {
        progress = 1.0f;
    }
    if (progress < 0.0f) {
        progress = 0.0f;
    }
    return progress;
}

int fnaf_timer_is_night_complete(const fnaf_game_timer *timer) {
    return timer->current_hour >= 6;
}

const char *fnaf_timer_get_hour_string(const fnaf_game_timer *timer) {
    if ((timer->current_hour >= 0) && (timer->current_hour < 7)) {
        return g_hour_strings[timer->current_hour];
    }
    return "6 AM";
}

int64_t fnaf_timer_get_tick_counter(const fnaf_game_timer *timer) {
    return timer->tick_counter;
}
