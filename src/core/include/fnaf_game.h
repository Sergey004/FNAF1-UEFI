/*
 * fnaf_game.h - the game state machine.
 *
 * Ported from the reference's Game.cpp.
 *
 * The Game owns the night timer, the power system, the doors, the cameras
 * and the animatronic AI, and advances them in the same order as the
 * reference. The screens that the reference keeps in its main loop (the
 * disclaimer, the menu, the 6 AM screen, the game over screen) live in the
 * shell, not here, exactly as in the reference.
 */
#ifndef FNAF_GAME_H
#define FNAF_GAME_H

#include "fnaf_ai.h"
#include "fnaf_cameras.h"
#include "fnaf_doors.h"
#include "fnaf_night_config.h"
#include "fnaf_power.h"
#include "fnaf_timer.h"
#include "fnaf_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * The events the game reports. The shell implements them; the game never
 * calls the platform directly.
 */
typedef struct {
    void (*on_jumpscare)(fnaf_animatronic_id animatronic, void *user);
    void (*on_power_out)(void *user);
    void (*on_music_box_start)(void *user);
    void (*on_music_box_stop)(void *user);
    void (*on_power_out_steps)(void *user);
    void (*on_night_complete)(int32_t night, void *user);
    void (*on_game_over)(void *user);
    void (*on_camera_change)(fnaf_camera_id camera, int reason, void *user);
    void (*on_animatronic_move)(fnaf_animatronic_id animatronic, fnaf_room_id room, void *user);
    void (*on_foxy_stage_change)(fnaf_foxy_stage stage, void *user);
    void (*on_foxy_door_bang)(float power_drained, void *user);
    void (*on_time_update)(int32_t hour, void *user);
    void (*on_power_update)(float power, void *user);
    void (*on_door_change)(fnaf_door_side side, int closed, void *user);
    void (*on_light_change)(fnaf_door_side side, int on, void *user);
    void *user;
} fnaf_game_callbacks;

/* Why the camera changed. */
#define FNAF_CAM_REASON_DOWN   0
#define FNAF_CAM_REASON_UP     1
#define FNAF_CAM_REASON_SWITCH 2

typedef struct {
    fnaf_game_state  state;
    int32_t          current_night;
    fnaf_game_callbacks callbacks;

    fnaf_game_timer  timer;
    fnaf_power_system power;
    fnaf_door_system doors;
    fnaf_camera_system cameras;
    fnaf_ai          ai;

    int32_t  last_ai_hour;
    int      halloween;

    /* Power-out sequence. */
    float    power_out_timer;
    int32_t  power_out_phase;
    double   power_out_phase_timer;
    double   power_out_roll_timer;
    int      freddy_face_lit;
    double   face_lit_timer;
    int32_t  face_phase;
    int      music_box_playing;

    int      debug_god_mode;
    int32_t  feed_static_ticks;
    int      bonnie_at_door_prev;
    int      chica_at_door_prev;
    int      freddy_in_office;

    /* Screen timers. */
    float    night_start_timer;
    float    jumpscare_timer;
    int      jumpscare_triggered;
    fnaf_animatronic_id jumpscare_animatronic;
    float    night_complete_timer;

    /*
     * The game's own generator. It starts at 42 and is deliberately not
     * reset between nights, which is what the reference does.
     */
    uint32_t simple_rng;
} fnaf_game;

/* Set up the game and start a night. */
void fnaf_game_init(fnaf_game *game, int32_t night);
void fnaf_game_init_custom_night(fnaf_game *game, const int32_t levels[4]);
void fnaf_game_set_callbacks(fnaf_game *game, const fnaf_game_callbacks *callbacks);

/* Advance the game by one logic tick. Returns the new state. */
fnaf_game_state fnaf_game_tick(fnaf_game *game);

/* Advance the door slides. Called once per rendered frame. */
void fnaf_game_tick_doors(fnaf_game *game, float delta_time);

/* The player's actions. */
void fnaf_game_toggle_camera(fnaf_game *game);
void fnaf_game_set_camera_up(fnaf_game *game, int up);
void fnaf_game_switch_camera(fnaf_game *game, fnaf_camera_id camera);
void fnaf_game_toggle_door(fnaf_game *game, int side);
void fnaf_game_toggle_light(fnaf_game *game, int side);

/* The state of the game, for the shell and the trace tool. */
fnaf_game_state fnaf_game_get_state(const fnaf_game *game);
int32_t fnaf_game_get_night(const fnaf_game *game);
float fnaf_game_get_power(const fnaf_game *game);
int32_t fnaf_game_get_hour(const fnaf_game *game);
fnaf_animatronic_id fnaf_game_get_jumpscare_animatronic(const fnaf_game *game);
float fnaf_game_get_jumpscare_duration_sec(const fnaf_game *game);
int fnaf_game_get_feed_static_ticks(const fnaf_game *game);
int fnaf_game_is_freddy_in_office(const fnaf_game *game);

const fnaf_ai *fnaf_game_get_ai(const fnaf_game *game);
const fnaf_door_system *fnaf_game_get_doors(const fnaf_game *game);
const fnaf_camera_system *fnaf_game_get_cameras(const fnaf_game *game);
const fnaf_game_timer *fnaf_game_get_timer(const fnaf_game *game);

#ifdef __cplusplus
}
#endif

#endif /* FNAF_GAME_H */
