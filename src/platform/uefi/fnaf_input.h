/*
 * fnaf_input.h - keyboard and mouse input for the UEFI backend.
 *
 * The keyboard is read through EFI_SIMPLE_TEXT_INPUT_EX_PROTOCOL, the mouse
 * through EFI_ABSOLUTE_POINTER_PROTOCOL or EFI_SIMPLE_POINTER_PROTOCOL -
 * whichever the firmware offers. Polling is non-blocking: the main loop
 * asks for events, it never waits on an event.
 */
#ifndef FNAF_INPUT_H
#define FNAF_INPUT_H

#include <Uefi.h>

#include "../platform.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Set up the input protocols. Returns EFI_SUCCESS if at least the keyboard
 * was found; a missing mouse is not an error, the game falls back to the
 * keyboard. */
EFI_STATUS fnaf_input_init(void);

/* Collect the pending events and the current mouse position. */
int fnaf_input_poll(fnaf_input_event *events, int max_events, fnaf_mouse_state *mouse);

/* Number of input reports that had to be dropped because the queue was
 * full, for the diagnostic log. */
uint32_t fnaf_input_dropped(void);

/* Description of the devices that were found, for the diagnostic log. */
const char *fnaf_input_description(void);

#ifdef __cplusplus
}
#endif

#endif /* FNAF_INPUT_H */
