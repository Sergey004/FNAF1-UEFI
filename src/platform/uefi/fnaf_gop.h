/*
 * fnaf_gop.h - graphics output.
 *
 * The game renders into its own BGRA8 buffer (1280x720) and this layer
 * pushes it to the screen. The GOP protocol is used exclusively; UGA and
 * the other legacy protocols are not touched.
 *
 * All pixel formats have to be handled: BGRx, RGBx, BitMask and BltOnly.
 * The buffer is blitted through EFI_GRAPHICS_OUTPUT_PROTOCOL->Blt, because
 * some firmware only exposes blit modes and no direct framebuffer access.
 */
#ifndef FNAF_GOP_H
#define FNAF_GOP_H

#include <Uefi.h>

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Set up the GOP protocol and pick a mode. Returns EFI_SUCCESS on success. */
EFI_STATUS fnaf_gop_init(void);

/* Restore the mode that was active before the game started. */
void fnaf_gop_shutdown(void);

/*
 * Blit the game frame buffer to the screen. The internal buffer is scaled
 * with nearest-neighbour sampling if the display mode is a different size;
 * the black bars are filled only when the mode or the size changes.
 */
void fnaf_gop_present(const uint8_t *framebuffer, uint32_t width, uint32_t height);

/* Human-readable description of the current mode, for the log. */
const char *fnaf_gop_mode_description(void);

/* Number of modes the firmware reported, for the log. */
uint32_t fnaf_gop_mode_count(void);

/* Description of mode `index`, for the log. Returns NULL if out of range. */
const char *fnaf_gop_mode_info(uint32_t index);

#ifdef __cplusplus
}
#endif

#endif /* FNAF_GOP_H */
