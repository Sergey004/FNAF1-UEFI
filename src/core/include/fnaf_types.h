/*
 * fnaf_types.h - the core types of the game, ported from the reference
 * project's Types.h.
 *
 * The reference uses a namespace and C++ fixed-width aliases; this port
 * uses plain C with stdint types and an fnaf_ prefix, as the spec requires.
 * The numeric values are identical to the reference so that the golden
 * traces line up.
 */
#ifndef FNAF_TYPES_H
#define FNAF_TYPES_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------ */
/* Rooms                                                               */
/* ------------------------------------------------------------------ */

typedef enum {
    FNAF_ROOM_SHOW_STAGE       = 0,
    FNAF_ROOM_DINING_AREA      = 1,
    FNAF_ROOM_PIRATE_COVE      = 2,
    FNAF_ROOM_WEST_HALL        = 3,
    FNAF_ROOM_WEST_HALL_CORNER = 4,
    FNAF_ROOM_SUPPLY_CLOSET    = 5,
    FNAF_ROOM_EAST_HALL        = 6,
    FNAF_ROOM_EAST_HALL_CORNER = 7,
    FNAF_ROOM_BACKSTAGE        = 8,
    FNAF_ROOM_KITCHEN          = 9,
    FNAF_ROOM_RESTROOMS        = 10,
    FNAF_ROOM_LEFT_DOOR        = 11,
    FNAF_ROOM_RIGHT_DOOR       = 12,
    FNAF_ROOM_OFFICE           = 13,
    FNAF_ROOM_NONE             = 255
} fnaf_room_id;

/* ------------------------------------------------------------------ */
/* Cameras                                                             */
/* ------------------------------------------------------------------ */

typedef enum {
    FNAF_CAM_1A = 0,
    FNAF_CAM_1B = 1,
    FNAF_CAM_1C = 2,
    FNAF_CAM_2A = 3,
    FNAF_CAM_2B = 4,
    FNAF_CAM_3  = 5,
    FNAF_CAM_4A = 6,
    FNAF_CAM_4B = 7,
    FNAF_CAM_5  = 8,
    FNAF_CAM_6  = 9,
    FNAF_CAM_7  = 10,
    FNAF_CAM_OFF = 255
} fnaf_camera_id;

/* ------------------------------------------------------------------ */
/* Animatronics                                                        */
/* ------------------------------------------------------------------ */

typedef enum {
    FNAF_ANIM_FREDDY = 0,
    FNAF_ANIM_BONNIE = 1,
    FNAF_ANIM_CHICA  = 2,
    FNAF_ANIM_FOXY   = 3,
    /* The reference doubles ANIM_COUNT as the Golden Freddy sentinel;
     * everything above it is a scare-only id. */
    FNAF_ANIM_COUNT  = 4,
    FNAF_ANIM_FREDDY_DARK = 5
} fnaf_animatronic_id;

/* Foxy's cove stages. */
typedef enum {
    FNAF_FOXY_STAGE_0 = 0, /* behind the curtain */
    FNAF_FOXY_STAGE_1 = 1, /* peeking out */
    FNAF_FOXY_STAGE_2 = 2, /* out of view */
    FNAF_FOXY_STAGE_3 = 3, /* lurking, approaching */
    FNAF_FOXY_STAGE_4 = 4, /* running down the west hall */
    FNAF_FOXY_STAGE_5 = 5  /* at the left door */
} fnaf_foxy_stage;

/* ------------------------------------------------------------------ */
/* Game states                                                         */
/* ------------------------------------------------------------------ */

typedef enum {
    FNAF_STATE_MENU           = 0,
    FNAF_STATE_NIGHT_START    = 1,
    FNAF_STATE_PLAYING        = 2,
    FNAF_STATE_POWER_OUT      = 3,
    FNAF_STATE_JUMPSCARE      = 4,
    FNAF_STATE_NIGHT_COMPLETE = 5,
    FNAF_STATE_GAME_OVER      = 6,
    FNAF_STATE_STATIC          = 7,
    FNAF_STATE_DISCLAIMER     = 8,
    FNAF_STATE_INTRO_AD        = 9,
    FNAF_STATE_CUSTOMIZE      = 10
} fnaf_game_state;

/* ------------------------------------------------------------------ */
/* Doors                                                               */
/* ------------------------------------------------------------------ */

typedef enum {
    FNAF_DOOR_LEFT  = 0,
    FNAF_DOOR_RIGHT = 1,
    FNAF_DOOR_COUNT = 2
} fnaf_door_side;

/* ------------------------------------------------------------------ */
/* Time constants (verified against the original event dump)          */
/* ------------------------------------------------------------------ */

#define FNAF_TICK_RATE           60.0
#define FNAF_HOUR_DURATION_SEC   90.0
#define FNAF_NIGHT_DURATION_SEC  535.0
#define FNAF_TICK_INTERVAL_SEC   (1.0 / FNAF_TICK_RATE)

#define FNAF_BONNIE_MOVE_INTERVAL_SEC 4.97
#define FNAF_CHICA_MOVE_INTERVAL_SEC  4.98
#define FNAF_FREDDY_MOVE_INTERVAL_SEC 3.02
#define FNAF_FOXY_MOVE_INTERVAL_SEC   5.01

#define FNAF_FOXY_RUN_TICKS            100
#define FNAF_FOXY_LURK_TICKS          1500
#define FNAF_FOXY_COOLDOWN_MIN_TICKS    50
#define FNAF_FOXY_COOLDOWN_RAND       1000
#define FNAF_FREDDY_DOOR_KILL_DENOM       4

#define FNAF_NIGHT_START_DISPLAY_SEC    3.0
#define FNAF_NIGHT_COMPLETE_DISPLAY_SEC 5.0
#define FNAF_POWER_OUT_ROLL_DENOM        5
#define FNAF_POWER_OUT_PHASE_MAX_SEC    20.0
#define FNAF_POWER_OUT_PHASE_ROLL_SEC    5.0
#define FNAF_POWER_OUT_STEPS_SEC         1.5

/*
 * Hour edges in ticks (60/s). The original's minute counter resets to 1
 * past 90, so the first hour lasts 90 s and every later hour 89 s.
 */
#define FNAF_HOUR_EDGE_0      0
#define FNAF_HOUR_EDGE_1      5400
#define FNAF_HOUR_EDGE_2      10740
#define FNAF_HOUR_EDGE_3      16080
#define FNAF_HOUR_EDGE_4      21420
#define FNAF_HOUR_EDGE_5      26760
#define FNAF_HOUR_EDGE_6      32100

/* ------------------------------------------------------------------ */
/* Power constants                                                     */
/* ------------------------------------------------------------------ */

#define FNAF_POWER_START_TENTHS       999
#define FNAF_FOXY_BANG_BASE_TENTHS     10
#define FNAF_FOXY_BANG_SCALE_TENTHS    50

/* ------------------------------------------------------------------ */
/* AI constants                                                        */
/* ------------------------------------------------------------------ */

#define FNAF_AI_LEVEL_MIN   0
#define FNAF_AI_LEVEL_MAX  20
#define FNAF_AI_ROLL_MAX    20
#define FNAF_FREDDY_DELAY_BASE 1000
#define FNAF_FREDDY_DELAY_PER_AI 100

#define FNAF_NIGHT_COUNT 7

/* ------------------------------------------------------------------ */
/* Animatronic state                                                   */
/* ------------------------------------------------------------------ */

typedef struct {
    fnaf_animatronic_id id;
    fnaf_room_id        current_room;
    int32_t             ai_level;
    int                 active;
    fnaf_foxy_stage     foxy_stage;
    int32_t             foxy_look_count;
    int32_t             foxy_run_timer;
    int                 foxy_running;
    int                 foxy_at_door;
    int                 at_door;
    int32_t             door_wait_ticks;
    int                 has_attacked;
} fnaf_animatronic;

/* ------------------------------------------------------------------ */
/* AI events                                                           */
/* ------------------------------------------------------------------ */

typedef enum {
    FNAF_AI_EVENT_NONE = 0,
    FNAF_AI_EVENT_MOVED = 1,
    FNAF_AI_EVENT_FOXY_STAGE_UP = 2,
    FNAF_AI_EVENT_FOXY_RUNNING = 3,
    FNAF_AI_EVENT_FOXY_AT_DOOR = 4,
    FNAF_AI_EVENT_FOXY_BANG = 5,
    FNAF_AI_EVENT_AT_DOOR = 6,
    FNAF_AI_EVENT_ATTACK = 7,
    FNAF_AI_EVENT_FREDDY_IN_OFFICE = 8
} fnaf_ai_event;

typedef struct {
    fnaf_ai_event       event;
    fnaf_animatronic_id animatronic;
    fnaf_room_id        new_room;
    fnaf_foxy_stage     foxy_stage;
    float               power_drained;
} fnaf_ai_tick_result;

#define FNAF_AI_MAX_RESULTS 16

/* ------------------------------------------------------------------ */
/* Night configuration                                                 */
/* ------------------------------------------------------------------ */

/* Order: Freddy, Bonnie, Chica, Foxy. */
typedef struct {
    int32_t night_number;
    int8_t  starting_levels[4];
    int     freddy_random_start;
} fnaf_night_config;

typedef struct {
    int32_t hour;
    int8_t  delta[4];
} fnaf_ai_hour_delta;

/* ------------------------------------------------------------------ */
/* Rooms                                                               */
/* ------------------------------------------------------------------ */

typedef struct {
    fnaf_room_id   id;
    const char    *name;
    fnaf_camera_id camera;
} fnaf_room_info;

typedef struct {
    fnaf_room_id from;
    fnaf_room_id to;
} fnaf_room_connection;

#ifdef __cplusplus
}
#endif

#endif /* FNAF_TYPES_H */
