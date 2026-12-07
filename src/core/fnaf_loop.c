/*
 * fnaf_game.c - the portable game loop.
 *
 * The simulation runs at a fixed 60 Hz step. Real time is accumulated and
 * drained in whole steps, so that the game logic sees the same tick
 * sequence regardless of how fast the host actually is.
 *
 * The reference runs its logic once per rendered frame, not on a wall
 * clock: its accumulator grows by exactly one 60th of a second per frame,
 * so one logic tick happens per frame. This loop does the same thing in
 * spirit - the accumulator is driven by real time, but the number of ticks
 * it produces is capped, and the door slides are advanced once per frame
 * rather than once per tick, exactly as in the reference.
 */
#include "include/fnaf_game.h"
#include "include/fnaf_loop.h"

#include "../platform/platform.h"

#include <stdint.h>

/* The fixed simulation step, in microseconds. */
#define FNAF_STEP_US 16667u

/*
 * The maximum number of steps that may run in one frame. Without this cap
 * a long stall would produce a burst of catch-up steps and a visible
 * freeze.
 */
#define FNAF_MAX_STEPS_PER_FRAME 5

static fnaf_game g_game;

static uint64_t g_previous_us;
static uint64_t g_accumulator_us;
static int      g_started;

void fnaf_game_init_night(int night) {
    fnaf_game_init(&g_game, (int32_t)night);
    g_previous_us = fnaf_platform_time_us();
    g_accumulator_us = 0u;
    g_started = 1;
}

fnaf_game_state fnaf_game_step(int ticks) {
    fnaf_game_state state = g_game.state;
    int             i;

    for (i = 0; i < ticks; i++) {
        state = fnaf_game_tick(&g_game);
        /* The door slides are a visual thing: once per frame. */
        fnaf_game_tick_doors(&g_game, (float)FNAF_TICK_INTERVAL_SEC);
    }
    return state;
}

fnaf_game_state fnaf_game_state_get(void) {
    return g_game.state;
}

const fnaf_game *fnaf_game_get_instance(void) {
    return &g_game;
}

void fnaf_game_run(void) {
    for (;;) {
        uint64_t now_us = fnaf_platform_time_us();
        uint64_t delta_us;
        int      steps = 0;

        if (!g_started) {
            fnaf_game_init_night(1);
        }

        if (now_us < g_previous_us) {
            /* The clock went backwards; restart the accumulator. */
            g_previous_us = now_us;
            continue;
        }

        delta_us = now_us - g_previous_us;
        g_previous_us = now_us;
        g_accumulator_us += delta_us;

        while ((g_accumulator_us >= FNAF_STEP_US) && (steps < FNAF_MAX_STEPS_PER_FRAME)) {
            g_accumulator_us -= FNAF_STEP_US;
            steps++;
            fnaf_game_tick(&g_game);
            /* The door slides advance once per frame, not once per tick. */
            fnaf_game_tick_doors(&g_game, (float)FNAF_TICK_INTERVAL_SEC);
        }

        if (steps == FNAF_MAX_STEPS_PER_FRAME) {
            /* Too far behind: drop the backlog rather than spiral. */
            g_accumulator_us = 0u;
        }

        /* Draw and present. */
        fnaf_platform_present();
    }
}
