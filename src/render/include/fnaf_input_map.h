/*
 * fnaf_input_map.h - the mouse-driven control scheme.
 *
 * The original PC game is played with the mouse:
 *
 *   - moving the cursor left or right turns the office view;
 *   - the doors and the lights are clicked on the left and the right of the
 *     office view;
 *   - moving the cursor to the strip at the bottom raises the camera
 *     tablet, and moving it away lowers it again;
 *   - clicking a camera label on the map switches to that camera;
 *   - MUTE CALL in the top left corner silences the phone call.
 *
 * The keyboard stays available as a fallback, so that the game can be
 * played on a machine with no pointing device:
 *
 *   Q / E   left and right light
 *   Z / C   left and right door
 *   Space   the camera tablet
 *   Esc     pause and back
 *   Enter and the arrows   the menus
 */
#ifndef FNAF_INPUT_MAP_H
#define FNAF_INPUT_MAP_H

#include "platform.h"

#include "fnaf_hotspots.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The actions the player can perform. */
typedef enum {
    FNAF_ACTION_NONE = 0,
    FNAF_ACTION_TOGGLE_LEFT_DOOR,
    FNAF_ACTION_TOGGLE_RIGHT_DOOR,
    FNAF_ACTION_TOGGLE_LEFT_LIGHT,
    FNAF_ACTION_TOGGLE_RIGHT_LIGHT,
    FNAF_ACTION_TOGGLE_TABLET,
    FNAF_ACTION_OPEN_TABLET,
    FNAF_ACTION_CLOSE_TABLET,
    FNAF_ACTION_SELECT_CAMERA,
    FNAF_ACTION_MUTE_CALL,
    FNAF_ACTION_PAUSE,
    FNAF_ACTION_CONFIRM,
    FNAF_ACTION_MENU_UP,
    FNAF_ACTION_MENU_DOWN,
    FNAF_ACTION_MENU_LEFT,
    FNAF_ACTION_MENU_RIGHT,
    FNAF_ACTION_BACK
} fnaf_action;

/* One action produced by the input layer. */
typedef struct {
    fnaf_action action;
    int         camera;   /* the camera for FNAF_ACTION_SELECT_CAMERA */
} fnaf_input_action;

/*
 * The state the input layer keeps between frames.
 */
typedef struct {
    int      mouse_present;
    int      mouse_x;
    int      mouse_y;
    int      look_dir;         /* -1, 0 or 1 */
    int      tablet_up;        /* 1 while the camera tablet is up */
    int      tablet_was_up;
    int      mute_call;
    int      camera_highlight; /* the camera that the mouse is over */
    int      keyboard_look;    /* the direction the arrow keys hold */
    int      use_keyboard;     /* 1 once a key has been used */
} fnaf_input_state;

/* Reset the state. */
void fnaf_input_map_reset(fnaf_input_state *state);

/*
 * Turn the platform's input into game actions. Returns the number of
 * actions written to `actions`.
 */
int fnaf_input_map_update(fnaf_input_state *state,
                           const fnaf_input_event *events, int event_count,
                           const fnaf_mouse_state *mouse,
                           fnaf_input_action *actions, int max_actions);

/*
 * The horizontal look direction, -1 to 1. The mouse position drives it; the
 * arrow keys are the fallback.
 */
float fnaf_input_map_get_look_dir(const fnaf_input_state *state);

#ifdef __cplusplus
}
#endif

#endif /* FNAF_INPUT_MAP_H */
