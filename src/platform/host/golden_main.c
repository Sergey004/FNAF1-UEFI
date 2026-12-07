/*
 * golden_main.c - the golden trace generator.
 *
 * Runs the port's game logic headlessly for a given night and seed and
 * prints a trace of the state after every simulation tick. The trace of the
 * reference implementation is compared against this one line by line.
 *
 * The trace holds everything the spec asks for: the room of every
 * animatronic, the power, the hour, the doors, the lights and the events.
 *
 * Usage: fnaf_golden <night> <seed> [ticks]
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../core/include/fnaf_loop.h"
#include "../../platform/platform.h"
#include "fnaf_host.h"

/* The events the game reports are collected into the trace. */
typedef struct {
    int      count;
    char     last[256];
} trace_sink;

static void trace_jumpscare(fnaf_animatronic_id animatronic, void *user) {
    trace_sink *sink = (trace_sink *)user;

    snprintf(sink->last, sizeof(sink->last), "jumpscare=%d", (int)animatronic);
    sink->count++;
}

static void trace_power_out(void *user) {
    trace_sink *sink = (trace_sink *)user;

    snprintf(sink->last, sizeof(sink->last), "power_out");
    sink->count++;
}

static void trace_night_complete(int32_t night, void *user) {
    trace_sink *sink = (trace_sink *)user;

    snprintf(sink->last, sizeof(sink->last), "night_complete=%d", (int)night);
    sink->count++;
}

static void trace_game_over(void *user) {
    trace_sink *sink = (trace_sink *)user;

    snprintf(sink->last, sizeof(sink->last), "game_over");
    sink->count++;
}

static void trace_animatronic_move(fnaf_animatronic_id animatronic, fnaf_room_id room,
                                    void *user) {
    trace_sink *sink = (trace_sink *)user;

    snprintf(sink->last, sizeof(sink->last), "move=%d:%d", (int)animatronic, (int)room);
    sink->count++;
}

static void trace_foxy_stage(fnaf_foxy_stage stage, void *user) {
    trace_sink *sink = (trace_sink *)user;

    snprintf(sink->last, sizeof(sink->last), "foxy_stage=%d", (int)stage);
    sink->count++;
}

static void trace_foxy_bang(float power_drained, void *user) {
    trace_sink *sink = (trace_sink *)user;

    snprintf(sink->last, sizeof(sink->last), "foxy_bang=%.1f", (double)power_drained);
    sink->count++;
}

int main(int argc, char **argv) {
    int         night = 1;
    int         seed = 42;
    int         ticks = 32100; /* one full night: 535 s at 60 Hz */
    fnaf_game   game;
    trace_sink  sink;
    fnaf_game_callbacks callbacks;
    int         i;

    if (argc < 3) {
        fprintf(stderr, "usage: %s <night> <seed> [ticks]\n", argv[0]);
        return 2;
    }

    night = atoi(argv[1]);
    seed = atoi(argv[2]);
    if (argc >= 4) {
        ticks = atoi(argv[3]);
    }

    fnaf_host_init();
    fnaf_platform_seed_random((uint64_t)(unsigned)seed);

    memset(&sink, 0, sizeof(sink));
    memset(&callbacks, 0, sizeof(callbacks));
    callbacks.on_jumpscare = trace_jumpscare;
    callbacks.on_power_out = trace_power_out;
    callbacks.on_night_complete = trace_night_complete;
    callbacks.on_game_over = trace_game_over;
    callbacks.on_animatronic_move = trace_animatronic_move;
    callbacks.on_foxy_stage_change = trace_foxy_stage;
    callbacks.on_foxy_door_bang = trace_foxy_bang;
    callbacks.user = &sink;

    /*
     * The game's own generator starts at 42 and is not reset between
     * nights, so the trace has to start from a fresh game object.
     */
    memset(&game, 0, sizeof(game));
    game.simple_rng = 42u;
    fnaf_game_set_callbacks(&game, &callbacks);
    fnaf_game_init(&game, night);

    for (i = 0; i < ticks; i++) {
        const fnaf_ai *ai = fnaf_game_get_ai(&game);
        const fnaf_door_system *doors = fnaf_game_get_doors(&game);
        const fnaf_animatronic *freddy = fnaf_ai_get_animatronic(ai, FNAF_ANIM_FREDDY);
        const fnaf_animatronic *bonnie = fnaf_ai_get_animatronic(ai, FNAF_ANIM_BONNIE);
        const fnaf_animatronic *chica = fnaf_ai_get_animatronic(ai, FNAF_ANIM_CHICA);
        const fnaf_animatronic *foxy = fnaf_ai_get_animatronic(ai, FNAF_ANIM_FOXY);

        sink.last[0] = '\0';

        printf("tick=%d state=%d hour=%d power=%.1f",
               i,
               (int)fnaf_game_get_state(&game),
               (int)fnaf_game_get_hour(&game),
               (double)fnaf_game_get_power(&game));

        printf(" rooms=%d,%d,%d,%d",
               (int)freddy->current_room, (int)bonnie->current_room,
               (int)chica->current_room, (int)foxy->current_room);

        printf(" levels=%d,%d,%d,%d",
               (int)fnaf_ai_get_level(ai, FNAF_ANIM_FREDDY),
               (int)fnaf_ai_get_level(ai, FNAF_ANIM_BONNIE),
               (int)fnaf_ai_get_level(ai, FNAF_ANIM_CHICA),
               (int)fnaf_ai_get_level(ai, FNAF_ANIM_FOXY));

        printf(" doors=%d,%d lights=%d,%d monitor=%d cam=%d",
               (int)fnaf_doors_is_door_closed(doors, FNAF_DOOR_LEFT),
               (int)fnaf_doors_is_door_closed(doors, FNAF_DOOR_RIGHT),
               (int)fnaf_doors_is_light_on(doors, FNAF_DOOR_LEFT),
               (int)fnaf_doors_is_light_on(doors, FNAF_DOOR_RIGHT),
               (int)fnaf_cameras_is_monitor_up(fnaf_game_get_cameras(&game)),
               (int)fnaf_cameras_get_current_camera(fnaf_game_get_cameras(&game)));

        printf(" foxy=%d static=%d", (int)fnaf_ai_get_foxy_stage(ai),
               (int)fnaf_game_get_feed_static_ticks(&game));

        if (sink.last[0] != '\0') {
            printf(" event=%s", sink.last);
        }
        printf("\n");

        fnaf_game_tick(&game);
        fnaf_game_tick_doors(&game, 1.0f / 60.0f);
    }

    fnaf_host_shutdown();
    return 0;
}
