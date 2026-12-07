/*
 * fnaf_ai.h - the animatronic AI.
 *
 * Ported from the reference's AnimatronicAI.
 *
 * The AI owns a linear congruential generator that is reset to 12345 at the
 * start of every night. The order in which that generator is consumed
 * matters: it is reproduced exactly, because a single extra or missing draw
 * shifts the whole night.
 */
#ifndef FNAF_AI_H
#define FNAF_AI_H

#include "fnaf_cameras.h"
#include "fnaf_doors.h"
#include "fnaf_power.h"
#include "fnaf_timer.h"
#include "fnaf_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    fnaf_animatronic animatronics[FNAF_ANIM_COUNT];

    fnaf_animatronic_id attacker;
    int    attack_occurred;

    uint32_t rng_state;
    double   opp_accum[FNAF_ANIM_COUNT];
    int32_t  move_who;

    /* Freddy */
    int     freddy_pending;
    int32_t freddy_delay_ticks;
    int     freddy_go;
    int     freddy_at_door_zone;
    int32_t freddy_path_index;
    int32_t freddy_door_roll_accum;

    /* Foxy */
    fnaf_foxy_stage foxy_stage;
    int32_t         foxy_run_timer;
    int32_t         foxy_lurk_timer;
    int32_t         foxy_tablet_cooldown;
    int32_t         foxy_cooldown_tick;
} fnaf_ai;

void fnaf_ai_reset(fnaf_ai *ai);

/* Set the AI level of an animatronic. A level above zero activates it. */
void fnaf_ai_set_level(fnaf_ai *ai, fnaf_animatronic_id id, int32_t level);

int32_t fnaf_ai_get_level(const fnaf_ai *ai, fnaf_animatronic_id id);

/* Seed the generator. A seed of zero is replaced with one. */
void fnaf_ai_seed_rng(fnaf_ai *ai, int32_t seed);

/*
 * Advance the AI by one logic tick and collect the events it produced.
 * Returns the number of events written to `results`.
 */
int32_t fnaf_ai_on_tick(fnaf_ai *ai, const fnaf_door_system *doors,
                         const fnaf_camera_system *cameras,
                         const fnaf_power_system *power,
                         const fnaf_game_timer *timer,
                         fnaf_ai_tick_result *results, int32_t max_results);

const fnaf_animatronic *fnaf_ai_get_animatronic(const fnaf_ai *ai, fnaf_animatronic_id id);

int fnaf_ai_is_animatronic_at_door(const fnaf_ai *ai, fnaf_animatronic_id id, int side);

fnaf_foxy_stage fnaf_ai_get_foxy_stage(const fnaf_ai *ai);

/* The generator, exposed so the game can reuse the same stream. */
int32_t fnaf_ai_random_range(fnaf_ai *ai, int32_t min, int32_t max);

#ifdef __cplusplus
}
#endif

#endif /* FNAF_AI_H */
