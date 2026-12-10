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

void fnaf_shell_run(fnaf_shell *shell, fnaf_game *game, fnaf_pak *pak) {
    fnaf_texture_cache textures;
    fnaf_render render;
    fnaf_input_state input;
    uint64_t previous_us = fnaf_platform_time_us();
    uint64_t accumulator_us = 0u;
    uint32_t frame_counter = 0u;
    uint32_t frames_at_last_log = 0u;

    fnaf_textures_init(&textures, pak);
    fnaf_render_init(&render, &textures);
    fnaf_input_map_reset(&input);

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
