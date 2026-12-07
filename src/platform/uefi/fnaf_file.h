/*
 * fnaf_file.h - file access through EFI_SIMPLE_FILE_SYSTEM_PROTOCOL.
 *
 * The volume is the one the boot image was loaded from, found via
 * EFI_LOADED_IMAGE_PROTOCOL, so that fnaf1.pak can sit next to BOOTX64.EFI.
 * Paths use backslashes, as the UEFI file protocol requires.
 */
#ifndef FNAF_FILE_H
#define FNAF_FILE_H

#include <Uefi.h>

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Locate the volume that holds the boot image. Returns EFI_SUCCESS on success. */
EFI_STATUS fnaf_file_init(void);

/* 1 if the volume was found and is usable. */
int fnaf_file_available(void);

/* Directory that holds the boot image, as a backslash-separated path. */
const char *fnaf_file_image_directory(void);

/*
 * Open a file. `path` is relative to the image directory unless it starts
 * with a backslash, in which case it is absolute within the volume.
 * Returns a handle >= 0, or -1 on failure.
 */
int fnaf_file_open(const char *path);

/* Read `bytes` at `offset`. Returns the number of bytes read, or -1. */
int64_t fnaf_file_read(int handle, void *dst, size_t bytes, uint64_t offset);

/* Write `bytes` at `offset`. Returns the number of bytes written, or -1. */
int64_t fnaf_file_write(int handle, const void *src, size_t bytes, uint64_t offset);

/* Close a handle. */
void fnaf_file_close(int handle);

/* 1 if the volume accepts writes. */
int fnaf_file_writable(void);

#ifdef __cplusplus
}
#endif

#endif /* FNAF_FILE_H */
