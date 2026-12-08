/*
 * fnaf_shell.h - the screens around the game.
 *
 * The reference keeps the disclaimer, the menu, the 6 AM screen and the
 * game over screen in its main loop rather than in the game logic, so
 * they live here too.
 */
#ifndef FNAF_SHELL_H
#define FNAF_SHELL_H

#include "fnaf_game.h"
#include "fnaf_menu.h"
#include "fnaf_pak.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The screens of the shell. */
typedef enum {
    FNAF_SHELL_DISCLAIMER = 0,
    FNAF_SHELL_MENU,
    FNAF_SHELL_INTRO_AD,
    FNAF_SHELL_CUSTOMIZE,
    FNAF_SHELL_NIGHT_END,
    FNAF_SHELL_GAME_OVER,
    FNAF_SHELL_COUNT
} fnaf_shell_screen;

typedef struct {
    fnaf_shell_screen screen;
    int32_t           frame_counter;
    int32_t           night;
    int32_t           last_completed_night;
    fnaf_menu         menu;
    int32_t           customize_levels[4];
    int32_t           customize_selection;
} fnaf_shell;

void fnaf_shell_init(fnaf_shell *shell);

/* The main loop. It returns when the player asks to leave. */
void fnaf_shell_run(fnaf_shell *shell, fnaf_game *game, fnaf_pak *pak);

#ifdef __cplusplus
}
#endif

#endif /* FNAF_SHELL_H */
