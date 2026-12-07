/*
 * fnaf_doors.h - the doors and the door lights.
 *
 * Ported from the reference's DoorSystem.
 *
 * The door has two states: the logical one (closed or open) and the visual
 * one (the position of the sliding panel, 0 = open, 1 = closed). The slide
 * takes 16/30 of a second. A click while the door is moving is ignored.
 *
 * The lights are mutually exclusive when toggled - switching one on turns
 * the other off - but the direct setter does not enforce that, which the
 * game relies on when it kills the lights.
 */
#ifndef FNAF_DOORS_H
#define FNAF_DOORS_H

#include "fnaf_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int   door_closed[2];
    float door_amount[2];
    float door_target[2];
    int   door_animating[2];
    int   light_on[2];
} fnaf_door_system;

void fnaf_doors_reset(fnaf_door_system *doors);

/*
 * Toggle a door. Returns the new logical state. A click during the slide
 * is ignored and returns the current state.
 */
int fnaf_doors_toggle_door(fnaf_door_system *doors, int side);

/* Set the logical state of a door and start the slide. */
void fnaf_doors_set_door(fnaf_door_system *doors, int side, int closed);

/* Set the visual position directly; this cancels the slide. */
void fnaf_doors_set_door_amount(fnaf_door_system *doors, int side, float amount);

/* Advance the slide. Called once per rendered frame, not per logic tick. */
void fnaf_doors_tick(fnaf_door_system *doors, float delta_time);

/* The logical state, ignoring whether the slide has finished. */
int fnaf_doors_is_door_closed(const fnaf_door_system *doors, int side);

/* The logical state, but only once the slide has settled. */
int fnaf_doors_is_door_settled_closed(const fnaf_door_system *doors, int side);

/* The visual position, 0 = open, 1 = closed. */
float fnaf_doors_get_door_amount(const fnaf_door_system *doors, int side);

/* Toggle a light; switching one on turns the other off. */
void fnaf_doors_toggle_light(fnaf_door_system *doors, int side);

/* Set a light directly, without the mutual exclusion. */
void fnaf_doors_set_light(fnaf_door_system *doors, int side, int on);

int fnaf_doors_is_light_on(const fnaf_door_system *doors, int side);

/* Start both doors opening and turn both lights off. */
void fnaf_doors_force_doors_open(fnaf_door_system *doors);
void fnaf_doors_force_lights_off(fnaf_door_system *doors);

#ifdef __cplusplus
}
#endif

#endif /* FNAF_DOORS_H */
