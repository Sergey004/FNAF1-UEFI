/*
 * fnaf_shell.c - the screens around the game.
 *
 * This is the FNAF 1 part of the reference project's main loop: the
 * disclaimer, the title menu, the night 7 setup, the newspaper of a new
 * game, the night card, the end of the night and the game over screen.
 *
 * The screens advance with the logic ticks, so they run at the right speed
 * whatever the frame rate is.
 */
#include "include/fnaf_shell.h"

#include "../platform/platform.h"
#include "../render/include/fnaf_hotspots.h"
#include "../render/include/fnaf_input_map.h"
#include "../render/include/fnaf_render.h"
#include "../render/include/fnaf_textures.h"
#include "include/fnaf_libc.h"
#include "include/fnaf_menu.h"

#include "../../audio/include/fnaf_sound.h"

#include "../platform/uefi/fnaf_uefi.h"

#include <stddef.h>

/* How long each screen runs, in logic ticks at 60 Hz. */
#define FNAF_SHELL_BOOT_LOCK_TICKS      30
#define FNAF_SHELL_DISCLAIMER_TICKS   2400
#define FNAF_SHELL_AD_LOCK_TICKS        30
#define FNAF_SHELL_INTRO_AD_TICKS     300
#define FNAF_SHELL_NIGHT_END_TICKS     300
#define FNAF_SHELL_GAME_OVER_TICKS    1200

#define FNAF_SHELL_INPUT_MAX 32

void fnaf_shell_init(fnaf_shell *shell) {
    fnaf_memset(shell, 0, sizeof(*shell));
    shell->screen = FNAF_SHELL_DISCLAIMER;
    fnaf_menu_init(&shell->menu);
}

/*
 * Advance the shell's screens. The counter is in logic ticks, so the
 * screens run at the right speed even when the frame rate is low.
 */
static void fnaf_shell_advance(fnaf_shell *shell, const fnaf_game *game) {
    switch (shell->screen) {
    case FNAF_SHELL_DISCLAIMER:
        if (shell->frame_counter >= FNAF_SHELL_DISCLAIMER_TICKS) {
            shell->screen = FNAF_SHELL_MENU;
            shell->frame_counter = 0;
        }
        break;

    case FNAF_SHELL_INTRO_AD:
        if (shell->frame_counter >= FNAF_SHELL_INTRO_AD_TICKS) {
            shell->screen = FNAF_SHELL_NIGHT_END;
            shell->frame_counter = 0;
        }
        break;

    case FNAF_SHELL_NIGHT_END:
        /* The night is over: the game logic decides when. */
        if (fnaf_game_get_state(game) == FNAF_STATE_MENU) {
            shell->screen = FNAF_SHELL_MENU;
            shell->frame_counter = 0;
            /* Save progress after completing a night. */
            fnaf_menu_save_progress(&shell->menu);
        }
        break;

    case FNAF_SHELL_GAME_OVER:
        if (shell->frame_counter >= FNAF_SHELL_GAME_OVER_TICKS) {
            shell->screen = FNAF_SHELL_MENU;
            shell->frame_counter = 0;
        }
        break;

    default:
        break;
    }
}

/* Play a sound by name from the pak (cached). */
static void fnaf_shell_play_sound(fnaf_sound_cache *cache, fnaf_pak *pak,
                                  fnaf_mixer *mixer, const char *name,
                                  int channel, int looping) {
    const fnaf_sound *sound = fnaf_sound_load(cache, pak, name);
    if (sound != NULL) {
        fnaf_sound_play(mixer, sound, channel, looping);
    }
}

/* ------------------------------------------------------------------ */
/* Game sound callbacks                                                 */
/* ------------------------------------------------------------------ */

/* The sound callback context. */
typedef struct {
    fnaf_sound_cache *cache;
    fnaf_pak         *pak;
    fnaf_mixer       *mixer;
} fnaf_shell_sound_ctx;

static fnaf_shell_sound_ctx g_sound_ctx;

static void fnaf_shell_sound_jumpscare(fnaf_animatronic_id animatronic, void *user) {
    (void)animatronic;
    (void)user;
    const char *name = NULL;

    /* Pick the jumpscare sound for this animatronic. */
    switch (animatronic) {
    case FNAF_ANIM_FREDDY:  name = "XSCREAM";  break;
    case FNAF_ANIM_BONNIE:  name = "XSCREAM";  break;
    case FNAF_ANIM_CHICA:   name = "XSCREAM";  break;
    case FNAF_ANIM_FOXY:    name = "XSCREAM";  break;
    default:                name = "XSCREAM";  break;
    }
    if (name != NULL) {
        fnaf_shell_play_sound(g_sound_ctx.cache, g_sound_ctx.pak,
                              g_sound_ctx.mixer, name, -1, 0);
    }
}

static void fnaf_shell_sound_power_out(void *user) {
    (void)user;
    fnaf_shell_play_sound(g_sound_ctx.cache, g_sound_ctx.pak,
                          g_sound_ctx.mixer, "POWERDOWN", -1, 0);
}

static void fnaf_shell_sound_music_box_start(void *user) {
    (void)user;
    fnaf_shell_play_sound(g_sound_ctx.cache, g_sound_ctx.pak,
                          g_sound_ctx.mixer, "MUSICBOX", -1, 1);
}

static void fnaf_shell_sound_music_box_stop(void *user) {
    (void)user;
    fnaf_sound_stop_channel(g_sound_ctx.mixer, -1);
}

static void fnaf_shell_sound_steps(void *user) {
    (void)user;
    fnaf_shell_play_sound(g_sound_ctx.cache, g_sound_ctx.pak,
                          g_sound_ctx.mixer, "STEPS", -1, 0);
}

static void fnaf_shell_sound_night_complete(int32_t night, void *user) {
    (void)night;
    (void)user;
    fnaf_shell_play_sound(g_sound_ctx.cache, g_sound_ctx.pak,
                          g_sound_ctx.mixer, "6AM", -1, 0);
}

static void fnaf_shell_sound_game_over(void *user) {
    (void)user;
    fnaf_shell_play_sound(g_sound_ctx.cache, g_sound_ctx.pak,
                          g_sound_ctx.mixer, "GAMEOVER", -1, 0);
}

static void fnaf_shell_sound_camera_change(fnaf_camera_id camera, int reason, void *user) {
    (void)camera;
    (void)reason;
    (void)user;
    fnaf_shell_play_sound(g_sound_ctx.cache, g_sound_ctx.pak,
                          g_sound_ctx.mixer, "CAMERA_UP", -1, 0);
}

static void fnaf_shell_sound_door_bang(float power_drained, void *user) {
    (void)power_drained;
    (void)user;
    fnaf_shell_play_sound(g_sound_ctx.cache, g_sound_ctx.pak,
                          g_sound_ctx.mixer, "KNOCK", -1, 0);
}

/* Register the sound callbacks with the game. */
static void fnaf_shell_register_sound_callbacks(fnaf_game *game) {
    fnaf_game_callbacks cb;

    fnaf_memset(&cb, 0, sizeof(cb));
    cb.on_jumpscare = fnaf_shell_sound_jumpscare;
    cb.on_power_out = fnaf_shell_sound_power_out;
    cb.on_music_box_start = fnaf_shell_sound_music_box_start;
    cb.on_music_box_stop = fnaf_shell_sound_music_box_stop;
    cb.on_power_out_steps = fnaf_shell_sound_steps;
    cb.on_night_complete = fnaf_shell_sound_night_complete;
    cb.on_game_over = fnaf_shell_sound_game_over;
    cb.on_camera_change = fnaf_shell_sound_camera_change;
    cb.on_foxy_door_bang = fnaf_shell_sound_door_bang;
    cb.user = &g_sound_ctx;

    fnaf_game_set_callbacks(game, &cb);
}

void fnaf_shell_run(fnaf_shell *shell, fnaf_game *game, fnaf_pak *pak) {
    fnaf_texture_cache textures;
    fnaf_render render;
    fnaf_input_state input;
    fnaf_sound_cache sound_cache;
    uint64_t previous_us = fnaf_platform_time_us();
    uint64_t accumulator_us = 0u;
    uint32_t frame_counter = 0u;
    uint32_t frames_at_last_log = 0u;

    fnaf_textures_init(&textures, pak);
    fnaf_render_init(&render, &textures);
    fnaf_input_map_reset(&input);
    fnaf_sound_cache_init(&sound_cache);

    g_sound_ctx.cache = &sound_cache;
    g_sound_ctx.pak = pak;
    g_sound_ctx.mixer = &g_mixer;

    fnaf_shell_register_sound_callbacks(game);

    /* Load saved progress before showing the menu. */
    fnaf_menu_load_progress(&shell->menu);

    render.target.width = FNAF_SCREEN_WIDTH;
    render.target.height = FNAF_SCREEN_HEIGHT;
    render.target.stride = FNAF_SCREEN_WIDTH * 4u;
    render.target.pixels = fnaf_platform_framebuffer();

    for (;;) {
        fnaf_input_event events[FNAF_SHELL_INPUT_MAX];
        fnaf_mouse_state mouse;
        fnaf_input_action actions[FNAF_SHELL_INPUT_MAX];
        uint64_t now_us = fnaf_platform_time_us();
        uint64_t delta_us;
        int      event_count;
        int      action_count;
        int      i;
        int      steps = 0;

        /* Collect the input. */
        event_count = fnaf_platform_poll_input(events, FNAF_SHELL_INPUT_MAX, &mouse);
        action_count = fnaf_input_map_update(&input, events, event_count, &mouse,
                                             actions, FNAF_SHELL_INPUT_MAX);

        /* The screens react to the actions. */
        int tablet_action_done = 0;
        for (i = 0; i < action_count; i++) {
            switch (actions[i].action) {
            case FNAF_ACTION_CONFIRM:
                if (shell->screen == FNAF_SHELL_DISCLAIMER) {
                    if (shell->frame_counter >= FNAF_SHELL_BOOT_LOCK_TICKS) {
                        shell->screen = FNAF_SHELL_MENU;
                        shell->frame_counter = 0;
                    }
                } else if (shell->screen == FNAF_SHELL_INTRO_AD) {
                    if (shell->frame_counter >= FNAF_SHELL_AD_LOCK_TICKS) {
                        shell->screen = FNAF_SHELL_NIGHT_END;
                        shell->frame_counter = 0;
                    }
                } else if (shell->screen == FNAF_SHELL_CUSTOMIZE) {
                    fnaf_game_init_custom_night(game, shell->customize_levels);
                    shell->screen = FNAF_SHELL_NIGHT_END;
                    shell->frame_counter = 0;
                } else if (shell->screen == FNAF_SHELL_MENU) {
                    fnaf_menu_action menu_action = fnaf_menu_update(
                        &shell->menu, 0, 0, 1, 0);

                    if (menu_action == FNAF_MENU_ACTION_START_NIGHT) {
                        int32_t night = fnaf_menu_get_selected_night(&shell->menu);

                        if (night == 7) {
                            shell->screen = FNAF_SHELL_CUSTOMIZE;
                            shell->frame_counter = 0;
                        } else {
                            fnaf_game_init(game, night);
                            shell->screen = fnaf_menu_last_start_was_new_game(&shell->menu)
                                ? FNAF_SHELL_INTRO_AD : FNAF_SHELL_NIGHT_END;
                            shell->frame_counter = 0;
                        }
                    }
                }
                break;

            case FNAF_ACTION_MENU_UP:
                if (shell->screen == FNAF_SHELL_MENU) {
                    fnaf_menu_update(&shell->menu, 1, 0, 0, 0);
                } else if (shell->screen == FNAF_SHELL_CUSTOMIZE) {
                    shell->customize_selection = (shell->customize_selection + 3) % 4;
                }
                break;

            case FNAF_ACTION_MENU_DOWN:
                if (shell->screen == FNAF_SHELL_MENU) {
                    fnaf_menu_update(&shell->menu, 0, 1, 0, 0);
                } else if (shell->screen == FNAF_SHELL_CUSTOMIZE) {
                    shell->customize_selection = (shell->customize_selection + 1) % 4;
                }
                break;

            case FNAF_ACTION_MENU_LEFT:
                if (shell->screen == FNAF_SHELL_CUSTOMIZE) {
                    int32_t *level = &shell->customize_levels[shell->customize_selection];

                    if (*level > 0) {
                        (*level)--;
                    }
                }
                break;

            case FNAF_ACTION_MENU_RIGHT:
                if (shell->screen == FNAF_SHELL_CUSTOMIZE) {
                    int32_t *level = &shell->customize_levels[shell->customize_selection];

                    if (*level < 20) {
                        (*level)++;
                    }
                }
                break;

            case FNAF_ACTION_PAUSE:
                /* The pause leaves the game for the menu. */
                if ((shell->screen == FNAF_SHELL_NIGHT_END) ||
                    (shell->screen == FNAF_SHELL_GAME_OVER)) {
                    shell->screen = FNAF_SHELL_MENU;
                    shell->frame_counter = 0;
                }
                break;

            case FNAF_ACTION_BACK:
                /* Back exits the game and returns to the UEFI shell. */
                if (shell->screen == FNAF_SHELL_MENU) {
                    return;
                }
                break;

            case FNAF_ACTION_TOGGLE_LEFT_DOOR:
                fnaf_game_toggle_door(game, FNAF_DOOR_LEFT);
                break;
            case FNAF_ACTION_TOGGLE_RIGHT_DOOR:
                fnaf_game_toggle_door(game, FNAF_DOOR_RIGHT);
                break;
            case FNAF_ACTION_TOGGLE_LEFT_LIGHT:
                fnaf_game_toggle_light(game, FNAF_DOOR_LEFT);
                break;
            case FNAF_ACTION_TOGGLE_RIGHT_LIGHT:
                fnaf_game_toggle_light(game, FNAF_DOOR_RIGHT);
                break;
            case FNAF_ACTION_TOGGLE_TABLET:
                if (!tablet_action_done) {
                    fnaf_game_toggle_camera(game);
                    tablet_action_done = 1;
                }
                break;
            case FNAF_ACTION_OPEN_TABLET:
                if (!fnaf_cameras_is_monitor_up(fnaf_game_get_cameras(game))) {
                    fnaf_game_toggle_camera(game);
                    tablet_action_done = 1;
                }
                break;
            case FNAF_ACTION_CLOSE_TABLET:
                if (fnaf_cameras_is_monitor_up(fnaf_game_get_cameras(game))) {
                    fnaf_game_set_camera_up(game, 0);
                    tablet_action_done = 1;
                }
                break;
            case FNAF_ACTION_SELECT_CAMERA:
                fnaf_game_switch_camera(game, (fnaf_camera_id)actions[i].camera);
                break;

            default:
                break;
            }
        }

        /* The logic ticks. */
        if (now_us < previous_us) {
            previous_us = now_us;
        } else {
            delta_us = now_us - previous_us;
            previous_us = now_us;
            accumulator_us += delta_us;

            while (accumulator_us >= 16667u) {
                accumulator_us -= 16667u;
                steps++;
                if (steps >= 5) {
                    accumulator_us = 0u;
                    break;
                }
                fnaf_game_tick(game);
                fnaf_game_tick_doors(game, 1.0f / 60.0f);
                shell->frame_counter++;
                fnaf_shell_advance(shell, game);
            }
        }

        frame_counter++;

        /* The diagnostics: the screen, the game and the frame rate. */
        if ((shell->frame_counter % 60) == 0 || (shell->frame_counter == 1)) {
            char note[128];
            uint32_t frames = frame_counter - frames_at_last_log;

            frames_at_last_log = frame_counter;
            fnaf_snprintf(note, sizeof(note),
                          "SHELL: screen=%d game=%d tick=%d fps=%u mouse=%d,%d",
                          (int)shell->screen, (int)fnaf_game_get_state(game),
                          (int)shell->frame_counter, (unsigned)frames,
                          mouse.present ? mouse.x : -1,
                          mouse.present ? mouse.y : -1);
            fnaf_platform_log(note);
        }

        /* Periodic render timing report (Stage 3a, step 1). */
        if ((shell->frame_counter % 60) == 0) {
            fnaf_timing_log();
        }

        /* Draw. */
        render.look_dir = fnaf_input_map_get_look_dir(&input);
        render.time += 1.0f / 60.0f;

        /* Shell screens are rendered by the shell, not by the game.
         * The game state is never MENU/DISCLAIMER/INTRO_AD/CUSTOMIZE —
         * those are owned by the shell, exactly as in the reference. */
        int stars = 0;
        if (shell->menu.last_completed_night > 0) stars = 1;
        if (shell->menu.last_completed_night > 1) stars = 2;
        if (shell->menu.last_completed_night > 2) stars = 3;

        switch (shell->screen) {
        case FNAF_SHELL_DISCLAIMER:
            fnaf_render_disclaimer(&render,
                ((int)(render.time * 2.0f)) % 2 == 0);
            break;
        case FNAF_SHELL_MENU:
            fnaf_render_title(&render, &shell->menu,
                shell->menu.has_save, stars);
            break;
        case FNAF_SHELL_INTRO_AD:
            fnaf_render_intro_ad(&render);
            break;
        case FNAF_SHELL_CUSTOMIZE:
            fnaf_render_customize(&render,
                shell->customize_levels, shell->customize_selection);
            break;
        default:
            fnaf_render_frame(&render, game);
            break;
        }

        /* Mix and submit audio. */
        if (fnaf_platform_audio_available()) {
            fnaf_platform_audio_frame();
        }

        fnaf_platform_present();
    }

    fnaf_textures_shutdown(&textures);
}
