/*
 * fnaf_game.c - the game state machine.
 *
 * Ported from the reference's Game.cpp.
 *
 * The update order is part of the behaviour and is reproduced exactly:
 *
 *   1. the timer advances, and the AI levels change when the hour does;
 *   2. the night ends at 6 AM, before anything else happens;
 *   3. the power drains, and an empty battery starts the dark sequence;
 *   4. the animatronics move.
 *
 * The game owns a second generator, which starts at 42 and is deliberately
 * not reset between nights - that is what the reference does, and it makes
 * Freddy's start level on night 4 depend on how many nights were played in
 * the same process.
 */
#include "include/fnaf_game.h"
#include "include/fnaf_rooms.h"

#include <stddef.h>
#include <stdint.h>

/* ------------------------------------------------------------------ */
/* Helpers                                                             */
/* ------------------------------------------------------------------ */

static int32_t fnaf_game_random_range(fnaf_game *game, int32_t min, int32_t max) {
    uint32_t value;
    int32_t  range;

    game->simple_rng = game->simple_rng * 1664525u + 1013904223u;
    value = game->simple_rng;

    range = max - min + 1;
    if (range <= 0) {
        return min;
    }
    return min + (int32_t)(value % (uint32_t)range);
}

static void fnaf_game_notify_time_update(fnaf_game *game) {
    if (game->callbacks.on_time_update != NULL) {
        game->callbacks.on_time_update(fnaf_timer_get_hour(&game->timer), game->callbacks.user);
    }
}

static void fnaf_game_notify_power_update(fnaf_game *game) {
    if (game->callbacks.on_power_update != NULL) {
        game->callbacks.on_power_update(fnaf_power_get_power(&game->power), game->callbacks.user);
    }
}

/* ------------------------------------------------------------------ */
/* Setup                                                               */
/* ------------------------------------------------------------------ */

void fnaf_game_set_callbacks(fnaf_game *game, const fnaf_game_callbacks *callbacks) {
    if (callbacks != NULL) {
        game->callbacks = *callbacks;
    }
}

void fnaf_game_init(fnaf_game *game, int32_t night) {
    const fnaf_night_config *config;
    int32_t i;

    game->current_night = night;
    config = fnaf_night_config_get(night);
    game->last_ai_hour = -1;

    /*
     * The reference reads the system date to decide whether the office is
     * dressed for Halloween. UEFI has no portable clock, so the port
     * leaves it off; the owner can turn it on if the date matters.
     */
    game->halloween = 0;

    fnaf_timer_reset(&game->timer);
    fnaf_power_reset(&game->power, night);
    fnaf_doors_reset(&game->doors);
    fnaf_cameras_reset(&game->cameras);
    fnaf_ai_reset(&game->ai);

    if (config != NULL) {
        for (i = 0; i < FNAF_ANIM_COUNT; i++) {
            fnaf_ai_set_level(&game->ai, (fnaf_animatronic_id)i, config->starting_levels[i]);
        }
        /* Night 4: Freddy starts at 1 + Random(2). */
        if (config->freddy_random_start) {
            fnaf_ai_set_level(&game->ai, FNAF_ANIM_FREDDY,
                              1 + fnaf_game_random_range(game, 1, 2));
        }
    }

    game->power_out_timer = 0.0f;
    game->power_out_phase = 0;
    game->power_out_phase_timer = 0.0;
    game->power_out_roll_timer = 0.0;
    game->freddy_face_lit = 0;
    game->face_lit_timer = 0.0;
    game->face_phase = 0;
    game->music_box_playing = 0;
    game->feed_static_ticks = 0;
    game->bonnie_at_door_prev = 0;
    game->chica_at_door_prev = 0;
    game->freddy_in_office = 0;
    game->night_start_timer = 0.0f;
    game->jumpscare_timer = 0.0f;
    game->jumpscare_triggered = 0;
    game->jumpscare_animatronic = FNAF_ANIM_FREDDY;
    game->night_complete_timer = 0.0f;

    game->state = FNAF_STATE_NIGHT_START;
}

void fnaf_game_init_custom_night(fnaf_game *game, const int32_t levels[4]) {
    fnaf_game_init(game, 7);

    fnaf_ai_set_level(&game->ai, FNAF_ANIM_FREDDY, levels[0]);
    fnaf_ai_set_level(&game->ai, FNAF_ANIM_BONNIE, levels[1]);
    fnaf_ai_set_level(&game->ai, FNAF_ANIM_CHICA, levels[2]);
    fnaf_ai_set_level(&game->ai, FNAF_ANIM_FOXY, levels[3]);
}

/* ------------------------------------------------------------------ */
/* The hourly AI deltas                                                 */
/* ------------------------------------------------------------------ */

static void fnaf_game_apply_hour_deltas(fnaf_game *game, int32_t hour) {
    int8_t levels[FNAF_ANIM_COUNT];
    int32_t h;
    int32_t k;

    if (hour <= game->last_ai_hour) {
        return;
    }

    for (h = game->last_ai_hour + 1; h <= hour; h++) {
        for (k = 0; k < FNAF_ANIM_COUNT; k++) {
            levels[k] = (int8_t)fnaf_ai_get_level(&game->ai, (fnaf_animatronic_id)k);
        }
        fnaf_night_config_apply_hour_delta(levels, h);
        for (k = 0; k < FNAF_ANIM_COUNT; k++) {
            fnaf_ai_set_level(&game->ai, (fnaf_animatronic_id)k, levels[k]);
        }
    }

    game->last_ai_hour = hour;
}

/* ------------------------------------------------------------------ */
/* Player actions                                                      */
/* ------------------------------------------------------------------ */

void fnaf_game_toggle_camera(fnaf_game *game) {
    int now_up;

    if (game->state != FNAF_STATE_PLAYING) {
        return;
    }
    if (fnaf_power_is_power_out(&game->power)) {
        return;
    }

    now_up = fnaf_cameras_toggle_monitor(&game->cameras);

    /* Raising the monitor kills both door lights. */
    if (now_up) {
        fnaf_doors_force_lights_off(&game->doors);
        if (game->callbacks.on_light_change != NULL) {
            game->callbacks.on_light_change(FNAF_DOOR_LEFT, 0, game->callbacks.user);
            game->callbacks.on_light_change(FNAF_DOOR_RIGHT, 0, game->callbacks.user);
        }
    }

    if (game->callbacks.on_camera_change != NULL) {
        game->callbacks.on_camera_change(fnaf_cameras_get_current_camera(&game->cameras),
                                         now_up ? FNAF_CAM_REASON_UP : FNAF_CAM_REASON_DOWN,
                                         game->callbacks.user);
    }
}

void fnaf_game_set_camera_up(fnaf_game *game, int up) {
    if (game->state != FNAF_STATE_PLAYING) {
        return;
    }
    if (fnaf_power_is_power_out(&game->power)) {
        return;
    }

    fnaf_cameras_set_monitor_up(&game->cameras, up);

    if (up) {
        fnaf_doors_force_lights_off(&game->doors);
        if (game->callbacks.on_light_change != NULL) {
            game->callbacks.on_light_change(FNAF_DOOR_LEFT, 0, game->callbacks.user);
            game->callbacks.on_light_change(FNAF_DOOR_RIGHT, 0, game->callbacks.user);
        }
    }

    if (game->callbacks.on_camera_change != NULL) {
        game->callbacks.on_camera_change(fnaf_cameras_get_current_camera(&game->cameras),
                                         up ? FNAF_CAM_REASON_UP : FNAF_CAM_REASON_DOWN,
                                         game->callbacks.user);
    }
}

void fnaf_game_switch_camera(fnaf_game *game, fnaf_camera_id camera) {
    if (game->state != FNAF_STATE_PLAYING) {
        return;
    }
    if (fnaf_power_is_power_out(&game->power)) {
        return;
    }

    fnaf_cameras_switch_camera(&game->cameras, camera);

    if (game->callbacks.on_camera_change != NULL) {
        game->callbacks.on_camera_change(fnaf_cameras_get_current_camera(&game->cameras),
                                         FNAF_CAM_REASON_SWITCH, game->callbacks.user);
    }
}

void fnaf_game_toggle_door(fnaf_game *game, int side) {
    if (game->state != FNAF_STATE_PLAYING) {
        return;
    }
    if (fnaf_power_is_power_out(&game->power)) {
        return;
    }
    fnaf_doors_toggle_door(&game->doors, side);
}

void fnaf_game_toggle_light(fnaf_game *game, int side) {
    if (game->state != FNAF_STATE_PLAYING) {
        return;
    }
    if (fnaf_power_is_power_out(&game->power)) {
        return;
    }
    fnaf_doors_toggle_light(&game->doors, side);
}

/* ------------------------------------------------------------------ */
/* The states                                                          */
/* ------------------------------------------------------------------ */

static void fnaf_game_process_night_start(fnaf_game *game) {
    game->night_start_timer += (float)FNAF_TICK_INTERVAL_SEC;

    if (game->night_start_timer >= FNAF_NIGHT_START_DISPLAY_SEC) {
        game->state = FNAF_STATE_PLAYING;
    }
}

static void fnaf_game_process_playing(fnaf_game *game) {
    fnaf_ai_tick_result results[FNAF_AI_MAX_RESULTS];
    int32_t count;
    int32_t i;
    int     camera_up;
    int     left_door;
    int     right_door;
    int     left_light;
    int     right_light;
    int     power_just_out;

    /* 1. The timer. */
    if (fnaf_timer_tick(&game->timer)) {
        fnaf_game_apply_hour_deltas(game, fnaf_timer_get_hour(&game->timer));
        fnaf_game_notify_time_update(game);
    }

    /* 2. The night ends at 6 AM, before anything else. */
    if (fnaf_timer_is_night_complete(&game->timer)) {
        game->state = FNAF_STATE_NIGHT_COMPLETE;
        game->night_complete_timer = 0.0f;
        if (game->callbacks.on_night_complete != NULL) {
            game->callbacks.on_night_complete(game->current_night, game->callbacks.user);
        }
        return;
    }

    /* 3. The power. The doors are billed once their slide has settled. */
    camera_up = fnaf_cameras_is_monitor_up(&game->cameras);
    left_door = fnaf_doors_is_door_settled_closed(&game->doors, FNAF_DOOR_LEFT);
    right_door = fnaf_doors_is_door_settled_closed(&game->doors, FNAF_DOOR_RIGHT);
    left_light = fnaf_doors_is_light_on(&game->doors, FNAF_DOOR_LEFT);
    right_light = fnaf_doors_is_light_on(&game->doors, FNAF_DOOR_RIGHT);

    power_just_out = 0;
    if (!game->debug_god_mode) {
        power_just_out = fnaf_power_tick(&game->power, camera_up, left_door, right_door,
                                         left_light, right_light);
        fnaf_game_notify_power_update(game);
    }

    if (power_just_out) {
        game->state = FNAF_STATE_POWER_OUT;
        game->power_out_timer = 0.0f;
        game->power_out_phase = 0;
        game->power_out_phase_timer = 0.0;
        game->power_out_roll_timer = 0.0;
        game->freddy_face_lit = 0;
        game->face_lit_timer = 0.0;
        game->music_box_playing = 0;

        fnaf_doors_force_doors_open(&game->doors);
        fnaf_doors_force_lights_off(&game->doors);
        fnaf_cameras_set_monitor_up(&game->cameras, 0);

        if (game->callbacks.on_power_out != NULL) {
            game->callbacks.on_power_out(game->callbacks.user);
        }
        if (game->callbacks.on_door_change != NULL) {
            game->callbacks.on_door_change(FNAF_DOOR_LEFT, 0, game->callbacks.user);
            game->callbacks.on_door_change(FNAF_DOOR_RIGHT, 0, game->callbacks.user);
        }
        if (game->callbacks.on_light_change != NULL) {
            game->callbacks.on_light_change(FNAF_DOOR_LEFT, 0, game->callbacks.user);
            game->callbacks.on_light_change(FNAF_DOOR_RIGHT, 0, game->callbacks.user);
        }
        return;
    }

    /* 4. The animatronics. */
    if (game->feed_static_ticks > 0) {
        game->feed_static_ticks--;
    }

    count = fnaf_ai_on_tick(&game->ai, &game->doors, &game->cameras, &game->power,
                            &game->timer, results, FNAF_AI_MAX_RESULTS);

    for (i = 0; i < count; i++) {
        const fnaf_ai_tick_result *result = &results[i];

        if (result->event == FNAF_AI_EVENT_ATTACK) {
            if (game->debug_god_mode) {
                /* God mode: the kill is ignored, but they keep moving. */
                continue;
            }
            fnaf_cameras_set_monitor_up(&game->cameras, 0);
            game->state = FNAF_STATE_JUMPSCARE;
            game->jumpscare_timer = 0.0f;
            game->jumpscare_triggered = 1;
            game->jumpscare_animatronic = result->animatronic;

            if (game->callbacks.on_jumpscare != NULL) {
                game->callbacks.on_jumpscare(result->animatronic, game->callbacks.user);
            }
            return;
        }

        if (result->event == FNAF_AI_EVENT_FOXY_AT_DOOR) {
            fnaf_cameras_set_monitor_up(&game->cameras, 0);
            fnaf_doors_force_lights_off(&game->doors);
            if (game->callbacks.on_light_change != NULL) {
                game->callbacks.on_light_change(FNAF_DOOR_LEFT, 0, game->callbacks.user);
                game->callbacks.on_light_change(FNAF_DOOR_RIGHT, 0, game->callbacks.user);
            }
        }

        if (result->event == FNAF_AI_EVENT_FREDDY_IN_OFFICE) {
            fnaf_doors_set_light(&game->doors, FNAF_DOOR_LEFT, 0);
            fnaf_doors_set_light(&game->doors, FNAF_DOOR_RIGHT, 0);
            game->freddy_in_office = 1;
        }

        if ((result->event == FNAF_AI_EVENT_FOXY_BANG) &&
            (game->callbacks.on_foxy_door_bang != NULL)) {
            game->callbacks.on_foxy_door_bang(result->power_drained, game->callbacks.user);
        }

        /*
         * An animatronic moving while its room is on screen makes the feed
         * glitch for five seconds.
         */
        if ((result->event == FNAF_AI_EVENT_MOVED) &&
            fnaf_cameras_is_monitor_up(&game->cameras) &&
            ((result->animatronic == FNAF_ANIM_BONNIE) ||
             (result->animatronic == FNAF_ANIM_CHICA)) &&
            (result->new_room != FNAF_ROOM_LEFT_DOOR) &&
            (result->new_room != FNAF_ROOM_RIGHT_DOOR) &&
            (fnaf_room_get_camera_room(fnaf_cameras_get_current_camera(&game->cameras)) ==
             result->new_room)) {
            game->feed_static_ticks = 300;
        }

        if ((result->event == FNAF_AI_EVENT_MOVED) &&
            (game->callbacks.on_animatronic_move != NULL)) {
            game->callbacks.on_animatronic_move(result->animatronic, result->new_room,
                                                game->callbacks.user);
        }

        /*
         * Arriving at or leaving the door zone turns that side's light off.
         * The snapshot of the last tick is what makes this an edge.
         */
        if ((result->event == FNAF_AI_EVENT_MOVED) &&
            ((result->animatronic == FNAF_ANIM_BONNIE) ||
             (result->animatronic == FNAF_ANIM_CHICA))) {
            const fnaf_animatronic *bonnie = fnaf_ai_get_animatronic(&game->ai, FNAF_ANIM_BONNIE);
            const fnaf_animatronic *chica = fnaf_ai_get_animatronic(&game->ai, FNAF_ANIM_CHICA);
            int bonnie_now_left = (bonnie->current_room == FNAF_ROOM_LEFT_DOOR);
            int chica_now_right = (chica->current_room == FNAF_ROOM_RIGHT_DOOR);

            if (bonnie_now_left != game->bonnie_at_door_prev) {
                fnaf_doors_set_light(&game->doors, FNAF_DOOR_LEFT, 0);
                if (game->callbacks.on_light_change != NULL) {
                    game->callbacks.on_light_change(FNAF_DOOR_LEFT, 0, game->callbacks.user);
                }
            }
            if (chica_now_right != game->chica_at_door_prev) {
                fnaf_doors_set_light(&game->doors, FNAF_DOOR_RIGHT, 0);
                if (game->callbacks.on_light_change != NULL) {
                    game->callbacks.on_light_change(FNAF_DOOR_RIGHT, 0, game->callbacks.user);
                }
            }
            game->bonnie_at_door_prev = bonnie_now_left;
            game->chica_at_door_prev = chica_now_right;
        }

        if ((result->event == FNAF_AI_EVENT_FOXY_STAGE_UP) &&
            (game->callbacks.on_foxy_stage_change != NULL)) {
            game->callbacks.on_foxy_stage_change(result->foxy_stage, game->callbacks.user);
        }
        if ((result->event == FNAF_AI_EVENT_FOXY_RUNNING) &&
            (game->callbacks.on_foxy_stage_change != NULL)) {
            game->callbacks.on_foxy_stage_change(FNAF_FOXY_STAGE_4, game->callbacks.user);
        }
    }
}

static void fnaf_game_process_power_out(fnaf_game *game) {
    const double dt = FNAF_TICK_INTERVAL_SEC;

    /* The clock keeps running. */
    if (fnaf_timer_tick(&game->timer)) {
        fnaf_game_apply_hour_deltas(game, fnaf_timer_get_hour(&game->timer));
        fnaf_game_notify_time_update(game);
    }
    game->power_out_timer += (float)FNAF_TICK_INTERVAL_SEC;

    /* 6 AM beats Freddy. */
    if (fnaf_timer_is_night_complete(&game->timer)) {
        if (game->music_box_playing && (game->callbacks.on_music_box_stop != NULL)) {
            game->callbacks.on_music_box_stop(game->callbacks.user);
        }
        game->music_box_playing = 0;
        game->state = FNAF_STATE_NIGHT_COMPLETE;
        game->night_complete_timer = 0.0f;
        if (game->callbacks.on_night_complete != NULL) {
            game->callbacks.on_night_complete(game->current_night, game->callbacks.user);
        }
        return;
    }

    game->power_out_phase_timer += dt;

    switch (game->power_out_phase) {
    case 0:
    case 1: {
        /* Phase 1: Freddy's face flickers, 25 % every half second. */
        if (game->power_out_phase == 1) {
            game->face_lit_timer += dt;
            if (game->face_lit_timer >= 0.5) {
                game->face_lit_timer -= 0.5;
                {
                    int lit = (fnaf_game_random_range(game, 1, 4) == 1);

                    if (lit && !game->freddy_face_lit) {
                        game->face_phase = (game->face_phase % 4) + 1;
                    }
                    game->freddy_face_lit = lit;
                }
            }
        }

        /* 20 % every five seconds advances the phase; so does twenty
         * seconds of waiting. */
        {
            int advance = 0;

            game->power_out_roll_timer += dt;
            if (game->power_out_roll_timer >= FNAF_POWER_OUT_PHASE_ROLL_SEC) {
                game->power_out_roll_timer -= FNAF_POWER_OUT_PHASE_ROLL_SEC;
                if (fnaf_game_random_range(game, 1, FNAF_POWER_OUT_ROLL_DENOM) == 1) {
                    advance = 1;
                }
            }
            if (game->power_out_phase_timer >= FNAF_POWER_OUT_PHASE_MAX_SEC) {
                advance = 1;
            }

            if (advance) {
                game->power_out_phase++;
                game->power_out_phase_timer = 0.0;
                game->power_out_roll_timer = 0.0;
                game->freddy_face_lit = 0;
                game->face_lit_timer = 0.0;

                if ((game->power_out_phase == 1) && !game->music_box_playing) {
                    game->music_box_playing = 1;
                    if (game->callbacks.on_music_box_start != NULL) {
                        game->callbacks.on_music_box_start(game->callbacks.user);
                    }
                }
                if (game->power_out_phase == 2) {
                    if (game->music_box_playing && (game->callbacks.on_music_box_stop != NULL)) {
                        game->callbacks.on_music_box_stop(game->callbacks.user);
                    }
                    game->music_box_playing = 0;
                    if (game->callbacks.on_power_out_steps != NULL) {
                        game->callbacks.on_power_out_steps(game->callbacks.user);
                    }
                }
            }
        }
        break;
    }

    case 2:
        /* The footsteps end in the dark kill. */
        if (game->power_out_phase_timer >= FNAF_POWER_OUT_STEPS_SEC) {
            game->state = FNAF_STATE_JUMPSCARE;
            game->jumpscare_timer = 0.0f;
            game->jumpscare_triggered = 1;
            game->jumpscare_animatronic = FNAF_ANIM_FREDDY_DARK;
            if (game->callbacks.on_jumpscare != NULL) {
                game->callbacks.on_jumpscare(FNAF_ANIM_FREDDY_DARK, game->callbacks.user);
            }
        }
        break;

    default:
        break;
    }
}

static void fnaf_game_process_jumpscare(fnaf_game *game) {
    game->jumpscare_timer += (float)FNAF_TICK_INTERVAL_SEC;

    if (game->jumpscare_timer >= fnaf_game_get_jumpscare_duration_sec(game)) {
        game->state = FNAF_STATE_GAME_OVER;
        if (game->callbacks.on_game_over != NULL) {
            game->callbacks.on_game_over(game->callbacks.user);
        }
    }
}

static void fnaf_game_process_night_complete(fnaf_game *game) {
    game->night_complete_timer += (float)FNAF_TICK_INTERVAL_SEC;

    if (game->night_complete_timer >= FNAF_NIGHT_COMPLETE_DISPLAY_SEC) {
        game->state = FNAF_STATE_MENU;
    }
}

/* ------------------------------------------------------------------ */
/* The tick                                                            */
/* ------------------------------------------------------------------ */

fnaf_game_state fnaf_game_tick(fnaf_game *game) {
    switch (game->state) {
    case FNAF_STATE_NIGHT_START:
        fnaf_game_process_night_start(game);
        break;
    case FNAF_STATE_PLAYING:
        fnaf_game_process_playing(game);
        break;
    case FNAF_STATE_POWER_OUT:
        fnaf_game_process_power_out(game);
        break;
    case FNAF_STATE_JUMPSCARE:
        fnaf_game_process_jumpscare(game);
        break;
    case FNAF_STATE_NIGHT_COMPLETE:
        fnaf_game_process_night_complete(game);
        break;
    default:
        break;
    }

    return game->state;
}

void fnaf_game_tick_doors(fnaf_game *game, float delta_time) {
    fnaf_doors_tick(&game->doors, delta_time);
}

/* ------------------------------------------------------------------ */
/* Accessors                                                           */
/* ------------------------------------------------------------------ */

fnaf_game_state fnaf_game_get_state(const fnaf_game *game) {
    return game->state;
}

int32_t fnaf_game_get_night(const fnaf_game *game) {
    return game->current_night;
}

float fnaf_game_get_power(const fnaf_game *game) {
    return fnaf_power_get_power(&game->power);
}

int32_t fnaf_game_get_hour(const fnaf_game *game) {
    return fnaf_timer_get_hour(&game->timer);
}

fnaf_animatronic_id fnaf_game_get_jumpscare_animatronic(const fnaf_game *game) {
    return game->jumpscare_animatronic;
}

float fnaf_game_get_jumpscare_duration_sec(const fnaf_game *game) {
    switch (game->jumpscare_animatronic) {
    case FNAF_ANIM_FREDDY:      return 1.05f;
    case FNAF_ANIM_FOXY:        return 0.85f;
    case FNAF_ANIM_BONNIE:      return 0.65f;
    case FNAF_ANIM_CHICA:       return 0.65f;
    case FNAF_ANIM_COUNT:       return 1.0f;
    case FNAF_ANIM_FREDDY_DARK: return 0.85f;
    default:                    return 1.5f;
    }
}

int fnaf_game_get_feed_static_ticks(const fnaf_game *game) {
    return game->feed_static_ticks;
}

int fnaf_game_is_freddy_in_office(const fnaf_game *game) {
    return game->freddy_in_office;
}

const fnaf_ai *fnaf_game_get_ai(const fnaf_game *game) {
    return &game->ai;
}

const fnaf_door_system *fnaf_game_get_doors(const fnaf_game *game) {
    return &game->doors;
}

const fnaf_camera_system *fnaf_game_get_cameras(const fnaf_game *game) {
    return &game->cameras;
}

const fnaf_game_timer *fnaf_game_get_timer(const fnaf_game *game) {
    return &game->timer;
}
