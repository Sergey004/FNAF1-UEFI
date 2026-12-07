/*
 * fnaf_timer.h - the night timer.
 *
 * Ported from the reference's GameTimer. The hour boundaries are the ones
 * verified against the original event dump: the first hour lasts 90 s and
 * every later hour 89 s, so a night is 32100 ticks.
 */
#ifndef FNAF_TIMER_H
#define FNAF_TIMER_H

#include "fnaf_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    double   elapsed_seconds;
    int32_t  current_hour;
    int64_t  tick_counter;
} fnaf_game_timer;

void fnaf_timer_reset(fnaf_game_timer *timer);

/* Advance the timer by one logic tick. Returns 1 if the hour changed. */
int fnaf_timer_tick(fnaf_game_timer *timer);

int32_t fnaf_timer_get_hour(const fnaf_game_timer *timer);
double  fnaf_timer_get_elapsed_seconds(const fnaf_game_timer *timer);
double  fnaf_timer_get_remaining_seconds(const fnaf_game_timer *timer);
float   fnaf_timer_get_progress(const fnaf_game_timer *timer);
int     fnaf_timer_is_night_complete(const fnaf_game_timer *timer);
const char *fnaf_timer_get_hour_string(const fnaf_game_timer *timer);
int64_t fnaf_timer_get_tick_counter(const fnaf_game_timer *timer);

#ifdef __cplusplus
}
#endif

#endif /* FNAF_TIMER_H */
