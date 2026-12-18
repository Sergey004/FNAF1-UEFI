/*
 * fnaf_menu.h - the title menu.
 *
 * Ported from the reference project's MenuSystem.
 */
#ifndef FNAF_MENU_H
#define FNAF_MENU_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The entries of the main menu. */
typedef enum {
    FNAF_MENU_NEW_GAME = 0,
    FNAF_MENU_CONTINUE,
    FNAF_MENU_DEV,
    FNAF_MENU_COUNT
} fnaf_menu_option;

/* What the menu asks the shell to do. */
typedef enum {
    FNAF_MENU_ACTION_NONE = 0,
    FNAF_MENU_ACTION_START_NIGHT,
    FNAF_MENU_ACTION_OPEN_DEV
} fnaf_menu_action;

typedef struct {
    fnaf_menu_option selection;
    int32_t         selected_night;
    int32_t         unlocked_night;
    int32_t         last_completed_night;
    int             has_save;
    int             last_start_was_new_game;
} fnaf_menu;

void fnaf_menu_init(fnaf_menu *menu);

/* Tell the menu what the player has finished, so that "continue" works. */
void fnaf_menu_set_progress(fnaf_menu *menu, int32_t last_completed_night);

/*
 * Feed the menu the player's input and work out what to do.
 *
 * `up` and `down` move the selection, `confirm` picks the entry.
 */
fnaf_menu_action fnaf_menu_update(fnaf_menu *menu, int up, int down, int confirm,
                                  int back);

/* The night the menu would start. */
int32_t fnaf_menu_get_selected_night(const fnaf_menu *menu);

int fnaf_menu_last_start_was_new_game(const fnaf_menu *menu);

/* Save the menu progress (unlocked night, last completed night, has_save)
 * to the boot device. Returns 0 on success, -1 on failure. */
int fnaf_menu_save_progress(const fnaf_menu *menu);

/* Load the menu progress from the boot device. Returns 0 on success,
 * -1 if no saved progress exists. */
int fnaf_menu_load_progress(fnaf_menu *menu);

#ifdef __cplusplus
}
#endif

#endif /* FNAF_MENU_H */
