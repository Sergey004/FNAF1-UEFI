/*
 * fnaf_menu.c - the title menu.
 *
 * Ported from the reference project's MenuSystem.cpp.
 */
#include "include/fnaf_menu.h"

#include "../platform/platform.h"
#include "include/fnaf_libc.h"

#include <stddef.h>

void fnaf_menu_init(fnaf_menu *menu) {
    menu->selection = FNAF_MENU_NEW_GAME;
    menu->selected_night = 1;
    menu->unlocked_night = 1;
    menu->last_completed_night = 0;
    menu->has_save = 0;
    menu->last_start_was_new_game = 0;
}

void fnaf_menu_set_progress(fnaf_menu *menu, int32_t last_completed_night) {
    menu->last_completed_night = last_completed_night;
    menu->has_save = (last_completed_night > 0);
    if (last_completed_night >= 7) {
        menu->unlocked_night = 7;
    } else {
        menu->unlocked_night = last_completed_night + 1;
    }
}

/* Is the entry playable? */
static int fnaf_menu_option_is_active(const fnaf_menu *menu, fnaf_menu_option option) {
    switch (option) {
    case FNAF_MENU_NEW_GAME:
        return 1;
    case FNAF_MENU_CONTINUE:
        return menu->has_save;
    default:
        /* The developer entry is hidden, but it is still reachable. */
        return 1;
    }
}

/*
 * Move the selection, skipping the entries that cannot be picked. The
 * selection wraps around.
 */
static void fnaf_menu_move(fnaf_menu *menu, int direction) {
    int i;

    for (i = 0; i < FNAF_MENU_COUNT; i++) {
        int next = ((int)menu->selection + direction + FNAF_MENU_COUNT) % FNAF_MENU_COUNT;

        menu->selection = (fnaf_menu_option)next;
        if (fnaf_menu_option_is_active(menu, menu->selection)) {
            return;
        }
    }
}

fnaf_menu_action fnaf_menu_update(fnaf_menu *menu, int up, int down, int confirm,
                                  int back) {
    fnaf_menu_action action = FNAF_MENU_ACTION_NONE;

    (void)back;

    if (up) {
        fnaf_menu_move(menu, -1);
    }
    if (down) {
        fnaf_menu_move(menu, 1);
    }

    if (confirm) {
        switch (menu->selection) {
        case FNAF_MENU_NEW_GAME:
            menu->selected_night = 1;
            menu->last_start_was_new_game = 1;
            action = FNAF_MENU_ACTION_START_NIGHT;
            break;

        case FNAF_MENU_CONTINUE:
            menu->selected_night = menu->last_completed_night + 1;
            if (menu->selected_night > 7) {
                menu->selected_night = 7;
            }
            if (menu->selected_night < 1) {
                menu->selected_night = 1;
            }
            menu->last_start_was_new_game = 0;
            action = FNAF_MENU_ACTION_START_NIGHT;
            break;

        case FNAF_MENU_DEV:
        default:
            action = FNAF_MENU_ACTION_OPEN_DEV;
            break;
        }
    }

    return action;
}

int32_t fnaf_menu_get_selected_night(const fnaf_menu *menu) {
    return menu->selected_night;
}

int fnaf_menu_last_start_was_new_game(const fnaf_menu *menu) {
    return menu->last_start_was_new_game;
}

/* Save progress to the boot device as an INI file (no extension).
 * Format: one "key=value" line per field, UTF-8. */
int fnaf_menu_save_progress(const fnaf_menu *menu) {
    int handle;
    char buffer[128];
    int   written;

    if (menu == NULL) {
        return -1;
    }

    handle = fnaf_platform_file_open("\\EFI\\FNAF\\fnaf_save");
    if (handle < 0) {
        return -1;
    }

    written = fnaf_snprintf(buffer, sizeof(buffer),
                            "last_completed_night=%d\nhas_save=%d\n",
                            menu->last_completed_night, menu->has_save);
    if (written > 0) {
        fnaf_platform_file_write(handle, buffer, (size_t)written, 0);
    }

    fnaf_platform_file_close(handle);
    return 0;
}

/* Load progress from the boot device. */
int fnaf_menu_load_progress(fnaf_menu *menu) {
    int     handle;
    char    buffer[256];
    int64_t read_bytes;
    int32_t last_completed_night = 0;
    int     has_save = 0;

    if (menu == NULL) {
        return -1;
    }

    handle = fnaf_platform_file_open("\\EFI\\FNAF\\fnaf_save");
    if (handle < 0) {
        return -1;
    }

    read_bytes = fnaf_platform_file_read(handle, buffer, sizeof(buffer) - 1u, 0);
    fnaf_platform_file_close(handle);
    if (read_bytes <= 0) {
        return -1;
    }
    buffer[read_bytes] = '\0';

    /* Parse INI lines: "key=value" one per line. */
    {
        char *p = buffer;

        while (*p != '\0') {
            /* Find end of line. */
            char *line_end = p;
            char *eq;

            while ((*line_end != '\0') && (*line_end != '\n')) {
                line_end++;
            }
            if (*line_end == '\n') {
                *line_end = '\0';
                line_end++;
            }

            /* Skip empty lines. */
            if (p[0] == '\0') {
                p = line_end;
                continue;
            }

            eq = p;
            while ((*eq != '\0') && (*eq != '=')) {
                eq++;
            }
            if (*eq == '=') {
                *eq = '\0';
                eq++;

                if (fnaf_strcmp(p, "last_completed_night") == 0) {
                    last_completed_night = (int32_t)fnaf_atoi(eq);
                } else if (fnaf_strcmp(p, "has_save") == 0) {
                    has_save = fnaf_atoi(eq);
                }
            }

            p = line_end;
        }
    }

    menu->last_completed_night = last_completed_night;
    menu->has_save = has_save;
    menu->unlocked_night = last_completed_night + 1;
    if (menu->unlocked_night > 7) {
        menu->unlocked_night = 7;
    }
    if (menu->unlocked_night < 1) {
        menu->unlocked_night = 1;
    }

    return 0;
}
