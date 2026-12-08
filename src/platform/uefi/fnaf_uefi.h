/*
 * fnaf_uefi.h - the few UEFI globals this project needs.
 *
 * A normal EDK2 module gets gBS, gST and gImageHandle from the EDK2 C
 * runtime, which this freestanding build does not have. The equivalents
 * are declared here and filled in by EfiMain before anything else runs.
 *
 * The names are deliberately different from the EDK2 ones so that it stays
 * obvious that these are the project's own globals.
 */
#ifndef FNAF_UEFI_H
#define FNAF_UEFI_H

#include <Uefi.h>

#include "../../audio/include/fnaf_mixer.h"

#ifdef __cplusplus
extern "C" {
#endif

extern EFI_SYSTEM_TABLE   *g_fnaf_st;
extern EFI_BOOT_SERVICES  *g_fnaf_bs;
extern EFI_HANDLE          g_fnaf_image_handle;

/* GUIDs defined in fnaf_guids.c. */
extern EFI_GUID gEfiPciIoProtocolGuid;

/* Audio buffer shared between the mixer and the platform audio layer. */
extern int16_t   *g_audio_block;
extern uint32_t   g_audio_block_frames;

/* The audio mixer state, accessible from the shell. */
extern fnaf_mixer g_mixer;

/*
 * Extract the file path from a device path, e.g. "\EFI\BOOT\BOOTX64.EFI".
 *
 * Only the file path node is used; the rest of the path describes the
 * device, which is located separately through the simple file system
 * protocol. Returns the number of characters written into `out` (without
 * the terminating NUL), or 0 if the path has no file path node.
 */
UINTN fnaf_device_path_to_file_path(EFI_DEVICE_PATH_PROTOCOL *device_path,
                                    CHAR16 *out, UINTN out_chars);

#ifdef __cplusplus
}
#endif

#endif /* FNAF_UEFI_H */
