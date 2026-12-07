/*
 * fnaf_input_map.c - the mouse-driven control scheme.
 *
 * See fnaf_input_map.h for the description of the scheme.
 */
#include "include/fnaf_input_map.h"

#include <stddef.h>

/* The centre of the frame is the neutral position of the look direction. */
#define FNAF_LOOK_CENTER  640
#define FNAF_LOOK_DEADZONE 90

void fnaf_input_map_reset(fnaf_input_state *state) {
    state->mouse_present = 0;
    state->mouse_x = FNAF_LOOK_CENTER;
    state->mouse_y = 0;
    state->look_dir = 0;
    state->tablet_up = 0;
    state->tablet_was_up = 0;
    state->mute_call = 0;
    state->camera_highlight = -1;
    state->keyboard_look = 0;
    state->use_keyboard = 0;
}

static void fnaf_input_map_push(fnaf_input_action *actions, int *count, int max_actions,
                                fnaf_action action, int camera) {
    if (*count >= max_actions) {
        return;
    }
    actions[*count].action = action;
    actions[*count].camera = camera;
    (*count)++;
}

/*
 * The horizontal direction the cursor points at. The dead zone in the
 * middle keeps the view still when the cursor is near the centre.
 */
static int fnaf_input_map_look_from_mouse(int x) {
    int delta = x - FNAF_LOOK_CENTER;

    if (delta > FNAF_LOOK_DEADZONE) {
        return 1;
    }
    if (delta < -FNAF_LOOK_DEADZONE) {
        return -1;
    }
    return 0;
}

int fnaf_input_map_update(fnaf_input_state *state,
                           const fnaf_input_event *events, int event_count,
                           const fnaf_mouse_state *mouse,
                           fnaf_input_action *actions, int max_actions) {
    int count = 0;
    int i;

    /* The mouse. */
    if ((mouse != NULL) && mouse->present) {
        state->mouse_present = 1;
        state->mouse_x = mouse->x;
        state->mouse_y = mouse->y;

        if (!state->use_keyboard) {
            state->look_dir = fnaf_input_map_look_from_mouse(mouse->x);
        }

        if (state->tablet_up) {
            int camera = fnaf_hotspot_camera_at(mouse->x, mouse->y);

            state->camera_highlight = camera;

            if ((mouse->pressed & FNAF_MOUSE_LEFT) && (camera >= 0)) {
                fnaf_input_map_push(actions, &count, max_actions,
                                    FNAF_ACTION_SELECT_CAMERA, camera);
            }
            /*
             * Moving the cursor away from the tablet's map lowers it, the
             * same way the original game does.
             */
            if ((mouse->dy < 0) && (mouse->y > 560)) {
                fnaf_input_map_push(actions, &count, max_actions,
                                    FNAF_ACTION_CLOSE_TABLET, -1);
            }
        } else {
            fnaf_hotspot_id hotspot = fnaf_hotspot_at(mouse->x, mouse->y, 0);

            if (mouse->pressed & FNAF_MOUSE_LEFT) {
                switch (hotspot) {
                case FNAF_HOTSPOT_LEFT_DOOR:
                    fnaf_input_map_push(actions, &count, max_actions,
                                        FNAF_ACTION_TOGGLE_LEFT_DOOR, -1);
                    break;
                case FNAF_HOTSPOT_RIGHT_DOOR:
                    fnaf_input_map_push(actions, &count, max_actions,
                                        FNAF_ACTION_TOGGLE_RIGHT_DOOR, -1);
                    break;
                case FNAF_HOTSPOT_LEFT_LIGHT:
                    fnaf_input_map_push(actions, &count, max_actions,
                                        FNAF_ACTION_TOGGLE_LEFT_LIGHT, -1);
                    break;
                case FNAF_HOTSPOT_RIGHT_LIGHT:
                    fnaf_input_map_push(actions, &count, max_actions,
                                        FNAF_ACTION_TOGGLE_RIGHT_LIGHT, -1);
                    break;
                case FNAF_HOTSPOT_MUTE_CALL:
                    fnaf_input_map_push(actions, &count, max_actions,
                                        FNAF_ACTION_MUTE_CALL, -1);
                    break;
                default:
                    break;
                }
            }

            /*
             * Moving the cursor onto the tablet strip raises the tablet.
             */
            if (hotspot == FNAF_HOTSPOT_TABLET) {
                fnaf_input_map_push(actions, &count, max_actions,
                                    FNAF_ACTION_OPEN_TABLET, -1);
            }
        }
    }

    /* The keyboard, as a fallback. */
    for (i = 0; i < event_count; i++) {
        const fnaf_input_event *event = &events[i];

        if (!event->pressed) {
            /* The console keyboard does not report releases, so the
             * keyboard look direction is cleared by the next key press
             * instead. */
            continue;
        }

        state->use_keyboard = 1;

        switch (event->key) {
        case FNAF_KEY_Q:
            fnaf_input_map_push(actions, &count, max_actions,
                                FNAF_ACTION_TOGGLE_LEFT_LIGHT, -1);
            break;
        case FNAF_KEY_E:
            fnaf_input_map_push(actions, &count, max_actions,
                                FNAF_ACTION_TOGGLE_RIGHT_LIGHT, -1);
            break;
        case FNAF_KEY_Z:
            fnaf_input_map_push(actions, &count, max_actions,
                                FNAF_ACTION_TOGGLE_LEFT_DOOR, -1);
            break;
        case FNAF_KEY_C:
            fnaf_input_map_push(actions, &count, max_actions,
                                FNAF_ACTION_TOGGLE_RIGHT_DOOR, -1);
            break;
        case FNAF_KEY_SPACE:
            fnaf_input_map_push(actions, &count, max_actions,
                                FNAF_ACTION_TOGGLE_TABLET, -1);
            break;
        case FNAF_KEY_ESCAPE:
            fnaf_input_map_push(actions, &count, max_actions,
                                FNAF_ACTION_PAUSE, -1);
            break;
        case FNAF_KEY_ENTER:
            fnaf_input_map_push(actions, &count, max_actions,
                                FNAF_ACTION_CONFIRM, -1);
            break;
        case FNAF_KEY_UP:
            fnaf_input_map_push(actions, &count, max_actions,
                                FNAF_ACTION_MENU_UP, -1);
            break;
        case FNAF_KEY_DOWN:
            fnaf_input_map_push(actions, &count, max_actions,
                                FNAF_ACTION_MENU_DOWN, -1);
            break;
        case FNAF_KEY_LEFT:
            state->keyboard_look = -1;
            fnaf_input_map_push(actions, &count, max_actions,
                                FNAF_ACTION_MENU_LEFT, -1);
            break;
        case FNAF_KEY_RIGHT:
            state->keyboard_look = 1;
            fnaf_input_map_push(actions, &count, max_actions,
                                FNAF_ACTION_MENU_RIGHT, -1);
            break;
        default:
            break;
        }
    }

    state->tablet_was_up = state->tablet_up;

    return count;
}

float fnaf_input_map_get_look_dir(const fnaf_input_state *state) {
    if (state->use_keyboard && (state->keyboard_look != 0)) {
        return (float)state->keyboard_look;
    }
    return (float)state->look_dir;
}
