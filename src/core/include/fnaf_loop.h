/*
 * fnaf_loop.h - the portable game loop and the trace entry points.
 */
#ifndef FNAF_LOOP_H
#define FNAF_LOOP_H

#include "fnaf_game.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Set up the game and start a night. */
void fnaf_game_init_night(int night);

/* Run exactly `ticks` simulation steps, without drawing. */
fnaf_game_state fnaf_game_step(int ticks);

/* The current state. */
fnaf_game_state fnaf_game_state_get(void);

/* The game instance, for the trace tool. */
const fnaf_game *fnaf_game_get_instance(void);

#ifdef __cplusplus
}
#endif

#endif /* FNAF_LOOP_H */
