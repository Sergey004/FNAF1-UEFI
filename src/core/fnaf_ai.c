/*
 * fnaf_ai.c - the animatronic AI.
 *
 * Ported from the reference's AnimatronicAI.cpp.
 *
 * The generator is a plain linear congruential one:
 *
 *     state = state * 1664525 + 1013904223
 *
 * The reference stores the state in a signed int and lets the multiply
 * overflow, which is undefined behaviour in C++ but works out the same as
 * an unsigned computation on x86. Here the state is a uint32_t, so the
 * arithmetic is defined and produces the same sequence.
 *
 * The order in which the generator is drawn from is part of the behaviour
 * and is reproduced exactly. In particular:
 *
 *   - a roll at AI level 20 does not consume a value;
 *   - Chica consumes a value even when she leaves the show stage, where
 *     the value is then ignored;
 *   - Bonnie is given her opportunity before Chica, so that the shared
 *     "move who?" channel ends up with Chica when both succeed.
 */
#include "include/fnaf_ai.h"
#include "include/fnaf_rooms.h"

#include <stddef.h>
#include <stdint.h>

/* Freddy's path through the building. */
static const fnaf_room_id g_freddy_path[7] = {
    FNAF_ROOM_SHOW_STAGE,
    FNAF_ROOM_DINING_AREA,
    FNAF_ROOM_RESTROOMS,
    FNAF_ROOM_KITCHEN,
    FNAF_ROOM_EAST_HALL,
    FNAF_ROOM_EAST_HALL_CORNER,
    FNAF_ROOM_RIGHT_DOOR
};

#define FNAF_FREDDY_PATH_LENGTH 7

/* ------------------------------------------------------------------ */
/* Generator                                                           */
/* ------------------------------------------------------------------ */

int32_t fnaf_ai_random_range(fnaf_ai *ai, int32_t min, int32_t max) {
    uint32_t value;
    int32_t  range;
    int32_t  result;

    ai->rng_state = ai->rng_state * 1664525u + 1013904223u;
    value = ai->rng_state;

    range = max - min + 1;
    if (range <= 0) {
        return min;
    }

    result = min + (int32_t)(value % (uint32_t)range);
    if (result > max) {
        result = max;
    }
    if (result < min) {
        result = min;
    }
    return result;
}

void fnaf_ai_seed_rng(fnaf_ai *ai, int32_t seed) {
    ai->rng_state = (uint32_t)seed;
    if (ai->rng_state == 0u) {
        ai->rng_state = 1u;
    }
}

/*
 * The AI roll: Random(20)+1 <= the AI level. A level of 20 always
 * succeeds without consuming a value, which keeps the generator in step
 * with the reference.
 */
static int fnaf_ai_check_roll(fnaf_ai *ai, int32_t ai_level) {
    int32_t roll;

    if (ai_level <= 0) {
        return 0;
    }
    if (ai_level >= FNAF_AI_ROLL_MAX) {
        return 1;
    }
    roll = fnaf_ai_random_range(ai, 1, FNAF_AI_ROLL_MAX);
    return roll <= ai_level;
}

/* ------------------------------------------------------------------ */
/* Results                                                             */
/* ------------------------------------------------------------------ */

static void fnaf_ai_add_result(fnaf_ai_tick_result *results, int32_t *count, int32_t max,
                                fnaf_ai_event event, fnaf_animatronic_id animatronic,
                                fnaf_room_id new_room, fnaf_foxy_stage stage,
                                float power_drained) {
    fnaf_ai_tick_result *result;

    if (*count >= max) {
        return;
    }

    result = &results[*count];
    result->event = event;
    result->animatronic = animatronic;
    result->new_room = new_room;
    result->foxy_stage = stage;
    result->power_drained = power_drained;
    (*count)++;
}

static void fnaf_ai_register_attack(fnaf_ai *ai, fnaf_animatronic_id animatronic,
                                     fnaf_ai_tick_result *results, int32_t *count,
                                     int32_t max) {
    fnaf_animatronic *anim = &ai->animatronics[animatronic];

    anim->has_attacked = 1;
    anim->current_room = FNAF_ROOM_OFFICE;
    ai->attack_occurred = 1;
    ai->attacker = animatronic;

    fnaf_ai_add_result(results, count, max, FNAF_AI_EVENT_ATTACK, animatronic,
                        FNAF_ROOM_OFFICE, FNAF_FOXY_STAGE_0, 0.0f);
}

/* ------------------------------------------------------------------ */
/* State                                                               */
/* ------------------------------------------------------------------ */

static void fnaf_ai_reset_animatronic(fnaf_animatronic *anim, fnaf_animatronic_id id,
                                      fnaf_room_id start_room, int32_t start_ai,
                                      int start_active) {
    anim->id = id;
    anim->current_room = start_room;
    anim->ai_level = start_ai;
    anim->active = start_active;
    anim->foxy_stage = FNAF_FOXY_STAGE_0;
    anim->foxy_look_count = 0;
    anim->foxy_run_timer = 0;
    anim->foxy_running = 0;
    anim->foxy_at_door = 0;
    anim->at_door = 0;
    anim->door_wait_ticks = 0;
    anim->has_attacked = 0;
}

void fnaf_ai_reset(fnaf_ai *ai) {
    int i;

    ai->attack_occurred = 0;
    ai->attacker = FNAF_ANIM_FREDDY;
    ai->rng_state = 12345u;
    ai->move_who = 0;
    ai->freddy_pending = 0;
    ai->freddy_delay_ticks = 0;
    ai->freddy_go = 0;
    ai->freddy_at_door_zone = 0;
    ai->freddy_path_index = 0;
    ai->freddy_door_roll_accum = 0;
    ai->foxy_stage = FNAF_FOXY_STAGE_0;
    ai->foxy_run_timer = 0;
    ai->foxy_lurk_timer = 0;
    ai->foxy_tablet_cooldown = 0;
    ai->foxy_cooldown_tick = 0;

    for (i = 0; i < FNAF_ANIM_COUNT; i++) {
        ai->opp_accum[i] = 0.0;
    }

    fnaf_ai_reset_animatronic(&ai->animatronics[FNAF_ANIM_FREDDY], FNAF_ANIM_FREDDY,
                               FNAF_ROOM_SHOW_STAGE, 0, 0);
    fnaf_ai_reset_animatronic(&ai->animatronics[FNAF_ANIM_BONNIE], FNAF_ANIM_BONNIE,
                               FNAF_ROOM_SHOW_STAGE, 0, 1);
    fnaf_ai_reset_animatronic(&ai->animatronics[FNAF_ANIM_CHICA], FNAF_ANIM_CHICA,
                               FNAF_ROOM_SHOW_STAGE, 0, 1);
    fnaf_ai_reset_animatronic(&ai->animatronics[FNAF_ANIM_FOXY], FNAF_ANIM_FOXY,
                               FNAF_ROOM_PIRATE_COVE, 0, 0);
}

void fnaf_ai_set_level(fnaf_ai *ai, fnaf_animatronic_id id, int32_t level) {
    fnaf_animatronic *anim;

    if ((id < 0) || (id >= FNAF_ANIM_COUNT)) {
        return;
    }
    if (level < FNAF_AI_LEVEL_MIN) {
        level = FNAF_AI_LEVEL_MIN;
    }
    if (level > FNAF_AI_LEVEL_MAX) {
        level = FNAF_AI_LEVEL_MAX;
    }

    anim = &ai->animatronics[id];
    anim->ai_level = level;
    if (level > 0) {
        anim->active = 1;
    }
}

int32_t fnaf_ai_get_level(const fnaf_ai *ai, fnaf_animatronic_id id) {
    if ((id < 0) || (id >= FNAF_ANIM_COUNT)) {
        return 0;
    }
    return ai->animatronics[id].ai_level;
}

const fnaf_animatronic *fnaf_ai_get_animatronic(const fnaf_ai *ai, fnaf_animatronic_id id) {
    if ((id < 0) || (id >= FNAF_ANIM_COUNT)) {
        return NULL;
    }
    return &ai->animatronics[id];
}

fnaf_foxy_stage fnaf_ai_get_foxy_stage(const fnaf_ai *ai) {
    return ai->foxy_stage;
}

int fnaf_ai_is_animatronic_at_door(const fnaf_ai *ai, fnaf_animatronic_id id, int side) {
    if ((id < 0) || (id >= FNAF_ANIM_COUNT)) {
        return 0;
    }
    if (!ai->animatronics[id].at_door) {
        return 0;
    }
    if (id == FNAF_ANIM_BONNIE) {
        return (side == FNAF_DOOR_LEFT);
    }
    if (id == FNAF_ANIM_CHICA) {
        return (side == FNAF_DOOR_RIGHT);
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* Movement opportunities                                              */
/* ------------------------------------------------------------------ */

static void fnaf_ai_run_opportunity(fnaf_ai *ai, fnaf_animatronic_id id, double interval,
                                    const fnaf_camera_system *cameras,
                                    fnaf_ai_tick_result *results, int32_t *count,
                                    int32_t max_results) {
    fnaf_animatronic *anim = &ai->animatronics[id];

    if (!anim->active || (anim->ai_level <= 0) || anim->has_attacked) {
        return;
    }

    ai->opp_accum[id] += FNAF_TICK_INTERVAL_SEC;
    if (ai->opp_accum[id] < interval) {
        return;
    }
    /* The remainder is kept, so the opportunities do not drift. */
    ai->opp_accum[id] -= interval;

    switch (id) {
    case FNAF_ANIM_BONNIE:
        if (fnaf_ai_check_roll(ai, anim->ai_level)) {
            ai->move_who = 1;
        }
        break;

    case FNAF_ANIM_CHICA:
        if (fnaf_ai_check_roll(ai, anim->ai_level)) {
            ai->move_who = 2;
        }
        break;

    case FNAF_ANIM_FREDDY:
        if (!ai->freddy_at_door_zone && !cameras->monitor_up &&
            fnaf_ai_check_roll(ai, anim->ai_level)) {
            ai->freddy_pending = 1;
        }
        break;

    case FNAF_ANIM_FOXY:
        if (!anim->foxy_running && !anim->foxy_at_door &&
            (ai->foxy_stage < FNAF_FOXY_STAGE_3) &&
            (ai->foxy_tablet_cooldown == 0) &&
            !fnaf_cameras_is_viewing_pirate_cove(cameras) &&
            fnaf_ai_check_roll(ai, anim->ai_level)) {
            ai->foxy_stage = (fnaf_foxy_stage)(ai->foxy_stage + 1);
            anim->foxy_stage = ai->foxy_stage;
            fnaf_ai_add_result(results, count, max_results, FNAF_AI_EVENT_FOXY_STAGE_UP,
                                FNAF_ANIM_FOXY, FNAF_ROOM_PIRATE_COVE, ai->foxy_stage, 0.0f);
        }
        break;

    default:
        break;
    }
}

/* ------------------------------------------------------------------ */
/* Bonnie                                                              */
/* ------------------------------------------------------------------ */

static void fnaf_ai_move_bonnie(fnaf_ai *ai, const fnaf_door_system *doors,
                                 fnaf_ai_tick_result *results, int32_t *count,
                                 int32_t max_results) {
    fnaf_animatronic *bonnie = &ai->animatronics[FNAF_ANIM_BONNIE];
    fnaf_room_id dest;
    int          move = 0;

    if (ai->move_who != 1) {
        return;
    }
    if (!bonnie->active || bonnie->has_attacked) {
        ai->move_who = 0;
        return;
    }

    dest = bonnie->current_room;

    if (bonnie->at_door) {
        /*
         * The door has to have settled: enter only when it is fully open,
         * retreat only when it is fully closed. A door mid-slide holds the
         * check and the channel stays claimed.
         */
        float amount = fnaf_doors_get_door_amount(doors, FNAF_DOOR_LEFT);

        if ((amount > 0.0f) && (amount < 1.0f)) {
            return;
        }
        if (!fnaf_doors_is_door_closed(doors, FNAF_DOOR_LEFT)) {
            dest = FNAF_ROOM_OFFICE;
            move = 1;
        } else {
            dest = FNAF_ROOM_DINING_AREA;
            move = 1;
        }
        bonnie->at_door = 0;
        bonnie->door_wait_ticks = 0;
    } else {
        int32_t choice = fnaf_ai_random_range(ai, 1, 2);

        switch (bonnie->current_room) {
        case FNAF_ROOM_SHOW_STAGE:
            dest = (choice == 1) ? FNAF_ROOM_BACKSTAGE : FNAF_ROOM_DINING_AREA;
            move = 1;
            break;
        case FNAF_ROOM_BACKSTAGE:
            dest = (choice == 1) ? FNAF_ROOM_DINING_AREA : FNAF_ROOM_WEST_HALL;
            move = 1;
            break;
        case FNAF_ROOM_DINING_AREA:
            dest = (choice == 1) ? FNAF_ROOM_BACKSTAGE : FNAF_ROOM_WEST_HALL;
            move = 1;
            break;
        case FNAF_ROOM_WEST_HALL:
            dest = (choice == 1) ? FNAF_ROOM_SUPPLY_CLOSET : FNAF_ROOM_WEST_HALL_CORNER;
            move = 1;
            break;
        case FNAF_ROOM_WEST_HALL_CORNER:
            dest = (choice == 1) ? FNAF_ROOM_SUPPLY_CLOSET : FNAF_ROOM_LEFT_DOOR;
            move = 1;
            break;
        case FNAF_ROOM_SUPPLY_CLOSET:
            dest = (choice == 1) ? FNAF_ROOM_LEFT_DOOR : FNAF_ROOM_WEST_HALL;
            move = 1;
            break;
        default:
            break;
        }
    }

    ai->move_who = 0;
    if (!move || (dest == bonnie->current_room)) {
        return;
    }

    bonnie->current_room = dest;
    fnaf_ai_add_result(results, count, max_results, FNAF_AI_EVENT_MOVED,
                        FNAF_ANIM_BONNIE, dest, FNAF_FOXY_STAGE_0, 0.0f);

    if (dest == FNAF_ROOM_LEFT_DOOR) {
        bonnie->at_door = 1;
        bonnie->door_wait_ticks = 0;
        fnaf_ai_add_result(results, count, max_results, FNAF_AI_EVENT_AT_DOOR,
                            FNAF_ANIM_BONNIE, dest, FNAF_FOXY_STAGE_0, 0.0f);
    } else if (dest == FNAF_ROOM_OFFICE) {
        fnaf_ai_register_attack(ai, FNAF_ANIM_BONNIE, results, count, max_results);
    }
}

/* ------------------------------------------------------------------ */
/* Chica                                                               */
/* ------------------------------------------------------------------ */

static void fnaf_ai_move_chica(fnaf_ai *ai, const fnaf_door_system *doors,
                                fnaf_ai_tick_result *results, int32_t *count,
                                int32_t max_results) {
    fnaf_animatronic *chica = &ai->animatronics[FNAF_ANIM_CHICA];
    fnaf_room_id dest;
    int          move = 0;

    if (ai->move_who != 2) {
        return;
    }
    if (!chica->active || chica->has_attacked) {
        ai->move_who = 0;
        return;
    }

    dest = chica->current_room;

    if (chica->at_door) {
        float amount = fnaf_doors_get_door_amount(doors, FNAF_DOOR_RIGHT);

        if ((amount > 0.0f) && (amount < 1.0f)) {
            return;
        }
        if (!fnaf_doors_is_door_closed(doors, FNAF_DOOR_RIGHT)) {
            dest = FNAF_ROOM_OFFICE;
            move = 1;
        } else {
            dest = FNAF_ROOM_EAST_HALL;
            move = 1;
        }
        chica->at_door = 0;
        chica->door_wait_ticks = 0;
    } else {
        /*
         * The value is drawn even when Chica leaves the show stage, where
         * it is then ignored. This keeps the generator in step.
         */
        int32_t choice = fnaf_ai_random_range(ai, 1, 2);

        switch (chica->current_room) {
        case FNAF_ROOM_SHOW_STAGE:
            dest = FNAF_ROOM_DINING_AREA;
            move = 1;
            break;
        case FNAF_ROOM_DINING_AREA:
            dest = (choice == 1) ? FNAF_ROOM_RESTROOMS : FNAF_ROOM_KITCHEN;
            move = 1;
            break;
        case FNAF_ROOM_KITCHEN:
            dest = (choice == 1) ? FNAF_ROOM_RESTROOMS : FNAF_ROOM_EAST_HALL;
            move = 1;
            break;
        case FNAF_ROOM_RESTROOMS:
            dest = (choice == 1) ? FNAF_ROOM_KITCHEN : FNAF_ROOM_EAST_HALL;
            move = 1;
            break;
        case FNAF_ROOM_EAST_HALL:
            dest = (choice == 1) ? FNAF_ROOM_DINING_AREA : FNAF_ROOM_EAST_HALL_CORNER;
            move = 1;
            break;
        case FNAF_ROOM_EAST_HALL_CORNER:
            dest = (choice == 1) ? FNAF_ROOM_EAST_HALL : FNAF_ROOM_RIGHT_DOOR;
            move = 1;
            break;
        default:
            break;
        }
    }

    ai->move_who = 0;
    if (!move || (dest == chica->current_room)) {
        return;
    }

    chica->current_room = dest;
    fnaf_ai_add_result(results, count, max_results, FNAF_AI_EVENT_MOVED,
                        FNAF_ANIM_CHICA, dest, FNAF_FOXY_STAGE_0, 0.0f);

    if (dest == FNAF_ROOM_RIGHT_DOOR) {
        chica->at_door = 1;
        chica->door_wait_ticks = 0;
        fnaf_ai_add_result(results, count, max_results, FNAF_AI_EVENT_AT_DOOR,
                            FNAF_ANIM_CHICA, dest, FNAF_FOXY_STAGE_0, 0.0f);
    } else if (dest == FNAF_ROOM_OFFICE) {
        fnaf_ai_register_attack(ai, FNAF_ANIM_CHICA, results, count, max_results);
    }
}

/* ------------------------------------------------------------------ */
/* Freddy                                                              */
/* ------------------------------------------------------------------ */

static void fnaf_ai_update_freddy(fnaf_ai *ai, const fnaf_door_system *doors,
                                   const fnaf_camera_system *cameras,
                                   fnaf_ai_tick_result *results, int32_t *count,
                                   int32_t max_results) {
    fnaf_animatronic *freddy = &ai->animatronics[FNAF_ANIM_FREDDY];
    fnaf_animatronic *bonnie = &ai->animatronics[FNAF_ANIM_BONNIE];
    fnaf_animatronic *chica  = &ai->animatronics[FNAF_ANIM_CHICA];

    if (!freddy->active || (freddy->ai_level <= 0) || freddy->has_attacked) {
        return;
    }

    /*
     * The door zone: a 25 % chance of a kill every second, with the
     * monitor down and the right door open.
     */
    if (ai->freddy_at_door_zone) {
        if (ai->foxy_stage >= FNAF_FOXY_STAGE_5) {
            /* Foxy owns the night while he is at the door. */
            ai->freddy_door_roll_accum = 0;
            return;
        }

        if (!cameras->monitor_up && !fnaf_doors_is_door_closed(doors, FNAF_DOOR_RIGHT)) {
            ai->freddy_door_roll_accum++;
            if (ai->freddy_door_roll_accum >= 60) {
                ai->freddy_door_roll_accum = 0;
                if (fnaf_ai_random_range(ai, 0, FNAF_FREDDY_DOOR_KILL_DENOM - 1) == 1) {
                    fnaf_ai_register_attack(ai, FNAF_ANIM_FREDDY, results, count, max_results);
                }
            }
        } else {
            ai->freddy_door_roll_accum = 0;
        }
        return;
    }

    /*
     * The decision at the east hall corner. It is fired by the monitor
     * going up: watching 4B holds Freddy, and with the door closed
     * watching 4A holds him too.
     *
     * This check happens before the delay counter, so it only sees a
     * "go" that was already pending when the tick started.
     */
    if ((freddy->current_room == FNAF_ROOM_EAST_HALL_CORNER) && ai->freddy_go) {
        fnaf_camera_id viewed = cameras->current_camera;

        if (cameras->monitor_up && (viewed != FNAF_CAM_4B)) {
            ai->freddy_go = 0;
            ai->freddy_pending = 0;
            ai->freddy_delay_ticks = 0;

            if (!fnaf_doors_is_door_closed(doors, FNAF_DOOR_RIGHT)) {
                freddy->current_room = FNAF_ROOM_RIGHT_DOOR;
                ai->freddy_at_door_zone = 1;
                fnaf_ai_add_result(results, count, max_results, FNAF_AI_EVENT_MOVED,
                                    FNAF_ANIM_FREDDY, FNAF_ROOM_RIGHT_DOOR, FNAF_FOXY_STAGE_0, 0.0f);
                fnaf_ai_add_result(results, count, max_results, FNAF_AI_EVENT_AT_DOOR,
                                    FNAF_ANIM_FREDDY, FNAF_ROOM_RIGHT_DOOR, FNAF_FOXY_STAGE_0, 0.0f);
                fnaf_ai_add_result(results, count, max_results, FNAF_AI_EVENT_FREDDY_IN_OFFICE,
                                    FNAF_ANIM_FREDDY, FNAF_ROOM_RIGHT_DOOR, FNAF_FOXY_STAGE_0, 0.0f);
            } else if (viewed != FNAF_CAM_4A) {
                freddy->current_room = FNAF_ROOM_EAST_HALL;
                ai->freddy_path_index = 4;
                fnaf_ai_add_result(results, count, max_results, FNAF_AI_EVENT_MOVED,
                                    FNAF_ANIM_FREDDY, FNAF_ROOM_EAST_HALL, FNAF_FOXY_STAGE_0, 0.0f);
            }
        }
        return;
    }

    /*
     * The delay counter. Watching Freddy's own camera resets it, and the
     * step only fires with the monitor down.
     */
    if (ai->freddy_pending) {
        if (cameras->monitor_up &&
            (fnaf_room_get_camera_room(cameras->current_camera) == freddy->current_room)) {
            ai->freddy_delay_ticks = 0;
        } else {
            ai->freddy_delay_ticks++;
        }

        if (!cameras->monitor_up &&
            (ai->freddy_delay_ticks >= FNAF_FREDDY_DELAY_BASE -
                                       freddy->ai_level * FNAF_FREDDY_DELAY_PER_AI)) {
            ai->freddy_pending = 0;
            ai->freddy_delay_ticks = 0;
            ai->freddy_go = 1;
        }
    }

    if (!ai->freddy_go) {
        return;
    }

    /* One step along the path. */
    ai->freddy_go = 0;

    if (ai->freddy_path_index >= FNAF_FREDDY_PATH_LENGTH - 2) {
        ai->freddy_path_index = FNAF_FREDDY_PATH_LENGTH - 2;
    }

    if (freddy->current_room == FNAF_ROOM_SHOW_STAGE) {
        /* Freddy cannot leave the stage while somebody else is on it. */
        if ((bonnie->current_room == FNAF_ROOM_SHOW_STAGE) ||
            (chica->current_room == FNAF_ROOM_SHOW_STAGE)) {
            return;
        }
    }
    if ((freddy->current_room == FNAF_ROOM_EAST_HALL) &&
        fnaf_doors_is_light_on(doors, FNAF_DOOR_RIGHT)) {
        /* The light on the right door holds Freddy back. */
        return;
    }

    ai->freddy_path_index++;
    freddy->current_room = g_freddy_path[ai->freddy_path_index];

    fnaf_ai_add_result(results, count, max_results, FNAF_AI_EVENT_MOVED,
                        FNAF_ANIM_FREDDY, freddy->current_room, FNAF_FOXY_STAGE_0, 0.0f);
}

/* ------------------------------------------------------------------ */
/* Foxy                                                                */
/* ------------------------------------------------------------------ */

static void fnaf_ai_update_foxy(fnaf_ai *ai, const fnaf_door_system *doors,
                                 const fnaf_camera_system *cameras,
                                 const fnaf_power_system *power,
                                 fnaf_ai_tick_result *results, int32_t *count,
                                 int32_t max_results) {
    fnaf_animatronic *foxy = &ai->animatronics[FNAF_ANIM_FOXY];

    /* Watching the west hall makes Foxy run. */
    if ((ai->foxy_stage == FNAF_FOXY_STAGE_3) && cameras->monitor_up &&
        (cameras->current_camera == FNAF_CAM_2A)) {
        ai->foxy_stage = FNAF_FOXY_STAGE_4;
        foxy->foxy_running = 1;
        foxy->foxy_run_timer = 0;
        ai->foxy_run_timer = 0;
        ai->foxy_lurk_timer = 0;
        fnaf_ai_add_result(results, count, max_results, FNAF_AI_EVENT_FOXY_RUNNING,
                            FNAF_ANIM_FOXY, FNAF_ROOM_WEST_HALL, FNAF_FOXY_STAGE_4, 0.0f);
        return;
    }

    /* Lurking: after 25 seconds Foxy is at the door. */
    if (ai->foxy_stage == FNAF_FOXY_STAGE_3) {
        ai->foxy_lurk_timer++;
        if (ai->foxy_lurk_timer > FNAF_FOXY_LURK_TICKS) {
            ai->foxy_stage = FNAF_FOXY_STAGE_5;
            foxy->foxy_at_door = 1;
            foxy->current_room = FNAF_ROOM_LEFT_DOOR;
            fnaf_ai_add_result(results, count, max_results, FNAF_AI_EVENT_FOXY_AT_DOOR,
                                FNAF_ANIM_FOXY, FNAF_ROOM_LEFT_DOOR, FNAF_FOXY_STAGE_5, 0.0f);
        }
        return;
    }

    /* Running: 1.67 seconds down the west hall. */
    if (ai->foxy_stage == FNAF_FOXY_STAGE_4) {
        ai->foxy_run_timer++;
        foxy->foxy_run_timer = ai->foxy_run_timer;
        if (ai->foxy_run_timer > FNAF_FOXY_RUN_TICKS) {
            ai->foxy_stage = FNAF_FOXY_STAGE_5;
            foxy->foxy_at_door = 1;
            foxy->current_room = FNAF_ROOM_LEFT_DOOR;
            fnaf_ai_add_result(results, count, max_results, FNAF_AI_EVENT_FOXY_AT_DOOR,
                                FNAF_ANIM_FOXY, FNAF_ROOM_LEFT_DOOR, FNAF_FOXY_STAGE_5, 0.0f);
        }
        return;
    }

    /* At the left door. */
    if (ai->foxy_stage == FNAF_FOXY_STAGE_5) {
        if (cameras->monitor_up) {
            /* Foxy waits while the tablet is up. */
            return;
        }

        if (!fnaf_doors_is_door_closed(doors, FNAF_DOOR_LEFT)) {
            fnaf_ai_register_attack(ai, FNAF_ANIM_FOXY, results, count, max_results);
        } else {
            int32_t drained_tenths = fnaf_power_foxy_door_bang((fnaf_power_system *)power);

            ai->foxy_stage = (fnaf_foxy_stage)fnaf_ai_random_range(ai, 0, 1);
            foxy->foxy_stage = ai->foxy_stage;
            foxy->foxy_at_door = 0;
            foxy->current_room = FNAF_ROOM_PIRATE_COVE;
            foxy->foxy_run_timer = 0;
            ai->foxy_run_timer = 0;
            ai->foxy_lurk_timer = 0;

            fnaf_ai_add_result(results, count, max_results, FNAF_AI_EVENT_FOXY_BANG,
                                FNAF_ANIM_FOXY, FNAF_ROOM_LEFT_DOOR, ai->foxy_stage,
                                (float)drained_tenths / 10.0f);
        }
    }
}

/* ------------------------------------------------------------------ */
/* The tick                                                            */
/* ------------------------------------------------------------------ */

int32_t fnaf_ai_on_tick(fnaf_ai *ai, const fnaf_door_system *doors,
                         const fnaf_camera_system *cameras,
                         const fnaf_power_system *power,
                         const fnaf_game_timer *timer,
                         fnaf_ai_tick_result *results, int32_t max_results) {
    int32_t count = 0;

    (void)timer;

    if (ai->attack_occurred) {
        return count;
    }
    if (power->power_out) {
        return count;
    }

    /*
     * The tablet cooldown: while any camera is up it is re-armed every
     * 0.1 s, otherwise it decays by one per tick.
     */
    ai->foxy_cooldown_tick++;
    if (cameras->monitor_up) {
        if (ai->foxy_cooldown_tick >= 6) {
            ai->foxy_cooldown_tick = 0;
            ai->foxy_tablet_cooldown = FNAF_FOXY_COOLDOWN_MIN_TICKS +
                                       fnaf_ai_random_range(ai, 0, FNAF_FOXY_COOLDOWN_RAND - 1);
        }
    } else {
        ai->foxy_cooldown_tick = 0;
        if (ai->foxy_tablet_cooldown > 0) {
            ai->foxy_tablet_cooldown--;
        }
    }

    /* The order matters: Bonnie before Chica. */
    fnaf_ai_run_opportunity(ai, FNAF_ANIM_BONNIE, FNAF_BONNIE_MOVE_INTERVAL_SEC,
                             cameras, results, &count, max_results);
    fnaf_ai_run_opportunity(ai, FNAF_ANIM_CHICA, FNAF_CHICA_MOVE_INTERVAL_SEC,
                             cameras, results, &count, max_results);
    fnaf_ai_run_opportunity(ai, FNAF_ANIM_FREDDY, FNAF_FREDDY_MOVE_INTERVAL_SEC,
                             cameras, results, &count, max_results);
    fnaf_ai_run_opportunity(ai, FNAF_ANIM_FOXY, FNAF_FOXY_MOVE_INTERVAL_SEC,
                             cameras, results, &count, max_results);

    fnaf_ai_move_bonnie(ai, doors, results, &count, max_results);
    fnaf_ai_move_chica(ai, doors, results, &count, max_results);
    fnaf_ai_update_freddy(ai, doors, cameras, results, &count, max_results);
    fnaf_ai_update_foxy(ai, doors, cameras, power, results, &count, max_results);

    return count;
}
