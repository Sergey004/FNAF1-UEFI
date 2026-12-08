/*
 * fnaf_input.c - keyboard and mouse input for the UEFI backend.
 *
 * Keyboard: EFI_SIMPLE_TEXT_INPUT_EX_PROTOCOL, polled in a loop until it
 * returns no more key strokes. UEFI 2.11 only defines scan codes for the
 * special keys (arrows, escape, function keys); printable characters arrive
 * as Unicode in EFI_KEY_DATA::UnicodeChar, so the letters are mapped from
 * there.
 *
 * Mouse: EFI_ABSOLUTE_POINTER_PROTOCOL is preferred because it reports
 * absolute coordinates; EFI_SIMPLE_POINTER_PROTOCOL is used as a fallback
 * with its relative motion accumulated onto the current position.
 *
 * UEFI's console keyboard does not report key releases. The game therefore
 * treats a key as "held" until a different key arrives or the key is
 * explicitly released by the keyboard-only mode (see the look direction
 * handling in the game layer).
 */
#include <Uefi.h>
#include <Protocol/SimpleTextInEx.h>
#include <Protocol/AbsolutePointer.h>
#include <Protocol/SimplePointer.h>

#include "fnaf_input.h"
#include "fnaf_log.h"
#include "../../core/include/fnaf_libc.h"
#include "../../core/include/fnaf_libc.h"
#include "fnaf_uefi.h"

#include <stdint.h>
#include "../../core/include/fnaf_libc.h"

typedef struct {
    EFI_SIMPLE_TEXT_INPUT_EX_PROTOCOL *text_in;
    EFI_ABSOLUTE_POINTER_PROTOCOL     *absolute;
    EFI_SIMPLE_POINTER_PROTOCOL       *simple;
    int                                have_mouse;
    uint32_t                           dropped;
    char                               description[192];
    uint32_t                           mouse_x;
    uint32_t                           mouse_y;
    int                                mouse_buttons;
    int                                previous_buttons;
} fnaf_input_state;

static fnaf_input_state g_input;

/* ------------------------------------------------------------------ */

static fnaf_key fnaf_scancode_to_key(uint16_t scancode) {
    switch (scancode) {
    case SCAN_UP:      return FNAF_KEY_UP;
    case SCAN_DOWN:    return FNAF_KEY_DOWN;
    case SCAN_RIGHT:   return FNAF_KEY_RIGHT;
    case SCAN_LEFT:    return FNAF_KEY_LEFT;
    case SCAN_ESC:     return FNAF_KEY_ESCAPE;
    default:           return FNAF_KEY_NONE;
    }
}

/*
 * UEFI 2.11 does not define scan codes for the printable keys, so they are
 * recognised by their Unicode value.
 */
static fnaf_key fnaf_unicode_to_key(CHAR16 unicode) {
    switch (unicode) {
    case L'\r':
    case L'\n':  return FNAF_KEY_ENTER;
    case L' ':   return FNAF_KEY_SPACE;
    case L'q':
    case L'Q':   return FNAF_KEY_Q;
    case L'e':
    case L'E':   return FNAF_KEY_E;
    case L'z':
    case L'Z':   return FNAF_KEY_Z;
    case L'c':
    case L'C':   return FNAF_KEY_C;
    default:     return FNAF_KEY_NONE;
    }
}

/* ------------------------------------------------------------------ */

EFI_STATUS fnaf_input_init(void) {
    EFI_STATUS status;
    size_t     pos = 0u;

    fnaf_memset(&g_input, 0, sizeof(g_input));

    status = g_fnaf_bs->LocateProtocol(&gEfiSimpleTextInputExProtocolGuid, NULL,
                                       (VOID **)&g_input.text_in);
    if (status != EFI_SUCCESS) {
        fnaf_log_write("INPUT: no keyboard protocol found");
        return status;
    }

    pos = (size_t)fnaf_snprintf(g_input.description, sizeof(g_input.description),
                           "keyboard=SimpleTextInEx");
    if (pos >= sizeof(g_input.description)) {
        pos = sizeof(g_input.description) - 1u;
    }

    status = g_fnaf_bs->LocateProtocol(&gEfiAbsolutePointerProtocolGuid, NULL,
                                       (VOID **)&g_input.absolute);
    if (status == EFI_SUCCESS) {
        g_input.have_mouse = 1;
        fnaf_snprintf(&g_input.description[pos], sizeof(g_input.description) - pos,
                 " mouse=AbsolutePointer");
        fnaf_log_write("INPUT: absolute pointer found");
        return EFI_SUCCESS;
    }

    status = g_fnaf_bs->LocateProtocol(&gEfiSimplePointerProtocolGuid, NULL,
                                       (VOID **)&g_input.simple);
    if (status == EFI_SUCCESS) {
        g_input.have_mouse = 1;
        fnaf_snprintf(&g_input.description[pos], sizeof(g_input.description) - pos,
                 " mouse=SimplePointer");
        fnaf_log_write("INPUT: simple pointer found");
        return EFI_SUCCESS;
    }

    fnaf_snprintf(&g_input.description[pos], sizeof(g_input.description) - pos,
             " mouse=none");
    fnaf_log_write("INPUT: no pointer protocol found, keyboard only");
    return EFI_SUCCESS;
}

/* ------------------------------------------------------------------ */

int fnaf_input_poll(fnaf_input_event *events, int max_events, fnaf_mouse_state *mouse) {
    int count = 0;
    int previous_x = (int)g_input.mouse_x;
    int previous_y = (int)g_input.mouse_y;

    /* Keyboard. */
    if (g_input.text_in != NULL) {
        EFI_KEY_DATA key;

        while (g_input.text_in->ReadKeyStrokeEx(g_input.text_in, &key) == EFI_SUCCESS) {
            fnaf_key mapped;
            int      pressed;

            mapped = fnaf_scancode_to_key(key.Key.ScanCode);
            if (mapped == FNAF_KEY_NONE) {
                mapped = fnaf_unicode_to_key(key.Key.UnicodeChar);
            }
            if (mapped == FNAF_KEY_NONE) {
                continue;
            }
            pressed = 1;

            {
                char note[64];
                fnaf_snprintf(note, sizeof(note), "INPUT: key %d pressed", (int)mapped);
                fnaf_log_write(note);
            }

            if (count < max_events) {
                events[count].key = mapped;
                events[count].pressed = pressed;
                count++;
            } else {
                g_input.dropped++;
            }
        }
    }

    /* Mouse. */
    if (mouse != NULL) {
        fnaf_memset(mouse, 0, sizeof(*mouse));
        mouse->present = g_input.have_mouse;

        if (g_input.absolute != NULL) {
            EFI_ABSOLUTE_POINTER_STATE state;

            if (g_input.absolute->GetState(g_input.absolute, &state) == EFI_SUCCESS) {
                /*
                 * The absolute pointer reports its own coordinate range;
                 * the game works in framebuffer pixels, so the position is
                 * normalised into the frame buffer here.
                 */
                EFI_ABSOLUTE_POINTER_MODE *mode = g_input.absolute->Mode;
                uint64_t range_x = (mode != NULL) ? (mode->AbsoluteMaxX - mode->AbsoluteMinX) : 0u;
                uint64_t range_y = (mode != NULL) ? (mode->AbsoluteMaxY - mode->AbsoluteMinY) : 0u;

                g_input.mouse_x = (uint32_t)state.CurrentX;
                g_input.mouse_y = (uint32_t)state.CurrentY;

                if ((range_x > 0u) && (range_y > 0u)) {
                    mouse->x = (int)((state.CurrentX - mode->AbsoluteMinX) * FNAF_FRAME_WIDTH / range_x);
                    mouse->y = (int)((state.CurrentY - mode->AbsoluteMinY) * FNAF_FRAME_HEIGHT / range_y);
                } else {
                    mouse->x = (int)state.CurrentX;
                    mouse->y = (int)state.CurrentY;
                }
                mouse->buttons = (state.ActiveButtons != 0u) ? FNAF_MOUSE_LEFT : 0;
            }
        } else if (g_input.simple != NULL) {
            EFI_SIMPLE_POINTER_STATE state;

            if (g_input.simple->GetState(g_input.simple, &state) == EFI_SUCCESS) {
                mouse->x = (int)(int64_t)g_input.mouse_x + (int)(int64_t)state.RelativeMovementX;
                mouse->y = (int)(int64_t)g_input.mouse_y + (int)(int64_t)state.RelativeMovementY;
                g_input.mouse_x = (uint32_t)(mouse->x < 0 ? 0 : mouse->x);
                g_input.mouse_y = (uint32_t)(mouse->y < 0 ? 0 : mouse->y);
                mouse->buttons = state.LeftButton ? FNAF_MOUSE_LEFT : 0;
                if (state.RightButton) {
                    mouse->buttons |= FNAF_MOUSE_RIGHT;
                }
            }
        }

        /* The edges of the mouse buttons. */
        mouse->dx = mouse->x - previous_x;
        mouse->dy = mouse->y - previous_y;
        mouse->pressed = mouse->buttons & ~g_input.previous_buttons;
        mouse->released = g_input.previous_buttons & ~mouse->buttons;
        g_input.previous_buttons = mouse->buttons;
    }

    return count;
}

uint32_t fnaf_input_dropped(void) {
    return g_input.dropped;
}

const char *fnaf_input_description(void) {
    return g_input.description;
}
