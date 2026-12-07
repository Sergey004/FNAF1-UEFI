/*
 * fnaf_doors.c - the doors and the door lights.
 *
 * Ported from the reference's DoorSystem.cpp.
 */
#include "include/fnaf_doors.h"

#include <stdint.h>

/* 16 frames at 30 fps. */
#define FNAF_DOOR_SLIDE_SEC (16.0f / 30.0f)

void fnaf_doors_reset(fnaf_door_system *doors) {
    int i;

    for (i = 0; i < FNAF_DOOR_COUNT; i++) {
        doors->door_closed[i] = 0;
        doors->door_amount[i] = 0.0f;
        doors->door_target[i] = 0.0f;
        doors->door_animating[i] = 0;
        doors->light_on[i] = 0;
    }
}

int fnaf_doors_toggle_door(fnaf_door_system *doors, int side) {
    if ((side < 0) || (side >= FNAF_DOOR_COUNT)) {
        return 0;
    }
    if (doors->door_animating[side]) {
        /* The door is moving: the click is ignored. */
        return doors->door_closed[side];
    }

    doors->door_closed[side] = !doors->door_closed[side];
    doors->door_target[side] = doors->door_closed[side] ? 1.0f : 0.0f;
    doors->door_animating[side] = 1;
    return doors->door_closed[side];
}

void fnaf_doors_set_door(fnaf_door_system *doors, int side, int closed) {
    if ((side < 0) || (side >= FNAF_DOOR_COUNT)) {
        return;
    }
    doors->door_closed[side] = closed;
    doors->door_target[side] = closed ? 1.0f : 0.0f;
    doors->door_animating[side] = 1;
}

void fnaf_doors_set_door_amount(fnaf_door_system *doors, int side, float amount) {
    if ((side < 0) || (side >= FNAF_DOOR_COUNT)) {
        return;
    }
    if (amount < 0.0f) {
        amount = 0.0f;
    }
    if (amount > 1.0f) {
        amount = 1.0f;
    }
    doors->door_amount[side] = amount;
    doors->door_target[side] = amount;
    doors->door_animating[side] = 0;
    doors->door_closed[side] = (amount >= 0.5f);
}

void fnaf_doors_tick(fnaf_door_system *doors, float delta_time) {
    int side;

    for (side = 0; side < FNAF_DOOR_COUNT; side++) {
        float current = doors->door_amount[side];
        float target = doors->door_target[side];

        if (current < target) {
            current += delta_time / FNAF_DOOR_SLIDE_SEC;
            if (current >= target) {
                current = target;
                doors->door_animating[side] = 0;
            }
        } else if (current > target) {
            current -= delta_time / FNAF_DOOR_SLIDE_SEC;
            if (current <= target) {
                current = target;
                doors->door_animating[side] = 0;
            }
        }
        doors->door_amount[side] = current;
    }
}

int fnaf_doors_is_door_closed(const fnaf_door_system *doors, int side) {
    if ((side < 0) || (side >= FNAF_DOOR_COUNT)) {
        return 0;
    }
    return doors->door_closed[side];
}

int fnaf_doors_is_door_settled_closed(const fnaf_door_system *doors, int side) {
    if ((side < 0) || (side >= FNAF_DOOR_COUNT)) {
        return 0;
    }
    return doors->door_closed[side] && !doors->door_animating[side];
}

float fnaf_doors_get_door_amount(const fnaf_door_system *doors, int side) {
    if ((side < 0) || (side >= FNAF_DOOR_COUNT)) {
        return 0.0f;
    }
    return doors->door_amount[side];
}

void fnaf_doors_toggle_light(fnaf_door_system *doors, int side) {
    int other;

    if ((side < 0) || (side >= FNAF_DOOR_COUNT)) {
        return;
    }
    doors->light_on[side] = !doors->light_on[side];
    if (doors->light_on[side]) {
        other = (side == FNAF_DOOR_LEFT) ? FNAF_DOOR_RIGHT : FNAF_DOOR_LEFT;
        doors->light_on[other] = 0;
    }
}

void fnaf_doors_set_light(fnaf_door_system *doors, int side, int on) {
    if ((side < 0) || (side >= FNAF_DOOR_COUNT)) {
        return;
    }
    doors->light_on[side] = on;
}

int fnaf_doors_is_light_on(const fnaf_door_system *doors, int side) {
    if ((side < 0) || (side >= FNAF_DOOR_COUNT)) {
        return 0;
    }
    return doors->light_on[side];
}

void fnaf_doors_force_doors_open(fnaf_door_system *doors) {
    int side;

    for (side = 0; side < FNAF_DOOR_COUNT; side++) {
        doors->door_closed[side] = 0;
        doors->door_target[side] = 0.0f;
        doors->door_animating[side] = 1;
    }
}

void fnaf_doors_force_lights_off(fnaf_door_system *doors) {
    int side;

    for (side = 0; side < FNAF_DOOR_COUNT; side++) {
        doors->light_on[side] = 0;
    }
}
