/*
 * fnaf_file.c - file access through EFI_SIMPLE_FILE_SYSTEM_PROTOCOL.
 *
 * The volume is located through EFI_LOADED_IMAGE_PROTOCOL, so that the data
 * directory is always the directory the boot image lives in - whether the
 * image was started from the boot menu or from the UEFI Shell.
 */
#include <Uefi.h>
#include <Protocol/LoadedImage.h>
#include <Protocol/SimpleFileSystem.h>

#include "fnaf_file.h"
#include "../../core/include/fnaf_libc.h"
#include "fnaf_log.h"
#include "fnaf_uefi.h"

#include <stdint.h>

#define FNAF_FILE_MAX_PATH 512
#define FNAF_FILE_MAX_OPEN 16

typedef struct {
    EFI_FILE_HANDLE file;
    int             in_use;
} fnaf_file_slot;

static EFI_FILE_PROTOCOL           *g_root;
static EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *g_volume;
static int                         g_writable;
static char                        g_directory[FNAF_FILE_MAX_PATH];
static fnaf_file_slot              g_slots[FNAF_FILE_MAX_OPEN];

static fnaf_file_slot *fnaf_slot_alloc(void) {
    int i;

    for (i = 0; i < FNAF_FILE_MAX_OPEN; i++) {
        if (!g_slots[i].in_use) {
            g_slots[i].in_use = 1;
            g_slots[i].file = NULL;
            return &g_slots[i];
        }
    }
    return NULL;
}

/* ------------------------------------------------------------------ */

/*
 * Copy the file path of the loaded image and strip the file name, so that
 * the result is the directory holding the image.
 */
static void fnaf_find_image_directory(EFI_LOADED_IMAGE_PROTOCOL *loaded) {
    CHAR16 wide[FNAF_FILE_MAX_PATH];
    UINTN  length;
    UINTN  i;

    g_directory[0] = '\0';

    if (loaded->FilePath == NULL) {
        return;
    }

    length = fnaf_device_path_to_file_path(loaded->FilePath, wide, FNAF_FILE_MAX_PATH);
    if (length == 0u) {
        return;
    }

    /* Strip the trailing file name, keeping the directory. */
    while ((length > 0u) && (wide[length - 1u] != L'\\')) {
        length--;
    }
    wide[length] = L'\0';

    for (i = 0u; (i < length) && (i < FNAF_FILE_MAX_PATH - 1u); i++) {
        g_directory[i] = (char)(uint8_t)wide[i];
    }
    g_directory[i] = '\0';
}

/* ------------------------------------------------------------------ */

EFI_STATUS fnaf_file_init(void) {
    EFI_STATUS                    status;
    EFI_LOADED_IMAGE_PROTOCOL    *loaded = NULL;

    /* Find the image handle of the running application. */
    status = g_fnaf_bs->HandleProtocol(g_fnaf_image_handle, &gEfiLoadedImageProtocolGuid,
                                       (VOID **)&loaded);
    if (status != EFI_SUCCESS) {
        fnaf_log_write("FS: no loaded image protocol");
        return status;
    }

    status = g_fnaf_bs->HandleProtocol(loaded->DeviceHandle, &gEfiSimpleFileSystemProtocolGuid,
                                       (VOID **)&g_volume);
    if (status != EFI_SUCCESS) {
        fnaf_log_write("FS: no simple file system on the image device");
        return status;
    }

    status = g_volume->OpenVolume(g_volume, &g_root);
    if (status != EFI_SUCCESS) {
        fnaf_log_write("FS: cannot open the volume");
        g_root = NULL;
        return status;
    }

    fnaf_find_image_directory(loaded);

    /* Probe for write access by creating and deleting a small file. */
    {
        EFI_FILE_HANDLE probe = NULL;
        static CHAR16   probe_name[] = L"\\fnaf_write_test.tmp";

        status = g_root->Open(g_root, &probe, probe_name,
                              EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE | EFI_FILE_MODE_CREATE, 0);
        if (status == EFI_SUCCESS) {
            g_writable = 1;
            probe->Delete(probe);
        } else {
            g_writable = 0;
            fnaf_log_write("FS: the volume is read only");
        }
    }

    fnaf_log_printf("FS: image directory is '%s'", g_directory);
    return EFI_SUCCESS;
}

int fnaf_file_available(void) {
    return g_root != NULL;
}

const char *fnaf_file_image_directory(void) {
    return g_directory;
}

int fnaf_file_writable(void) {
    return g_writable;
}

/* ------------------------------------------------------------------ */

/* Copy an ASCII path into a UTF-16 path. */
static UINTN fnaf_to_wide(const char *src, CHAR16 *dst, UINTN dst_chars) {
    UINTN i = 0u;

    while ((src[i] != '\0') && (i + 1u < dst_chars)) {
        dst[i] = (CHAR16)(uint8_t)src[i];
        i++;
    }
    dst[i] = L'\0';
    return i;
}

int fnaf_file_open(const char *path) {
    fnaf_file_slot *slot;
    EFI_FILE_HANDLE file = NULL;
    EFI_STATUS      status;
    CHAR16          wide[FNAF_FILE_MAX_PATH];

    if (g_root == NULL || path == NULL) {
        return -1;
    }

    /* Build the absolute path inside the volume. */
    if (path[0] == '\\') {
        fnaf_to_wide(path, wide, FNAF_FILE_MAX_PATH);
    } else {
        CHAR16 relative[FNAF_FILE_MAX_PATH];
        UINTN  directory_length;
        UINTN  i;

        fnaf_to_wide(path, relative, FNAF_FILE_MAX_PATH);
        directory_length = fnaf_to_wide(g_directory, wide, FNAF_FILE_MAX_PATH);

        if (directory_length + fnaf_strlen(path) + 2u > FNAF_FILE_MAX_PATH) {
            return -1;
        }
        wide[directory_length] = L'\\';
        for (i = 0u; (relative[i] != L'\0') && (directory_length + 2u + i < FNAF_FILE_MAX_PATH); i++) {
            wide[directory_length + 1u + i] = relative[i];
        }
        wide[directory_length + 1u + i] = L'\0';
    }

    status = g_root->Open(g_root, &file, wide, EFI_FILE_MODE_READ, 0);
    if (status != EFI_SUCCESS) {
        return -1;
    }

    slot = fnaf_slot_alloc();
    if (slot == NULL) {
        file->Close(file);
        return -1;
    }
    slot->file = file;
    return (int)(slot - g_slots);
}

int64_t fnaf_file_read(int handle, void *dst, size_t bytes, uint64_t offset) {
    fnaf_file_slot *slot;
    EFI_STATUS     status;
    UINTN          read = 0;

    if (handle < 0 || handle >= FNAF_FILE_MAX_OPEN) {
        return -1;
    }
    slot = &g_slots[handle];
    if (!slot->in_use || slot->file == NULL) {
        return -1;
    }
    if (bytes == 0u) {
        return 0;
    }

    status = slot->file->SetPosition(slot->file, (UINT64)offset);
    if (status != EFI_SUCCESS) {
        return -1;
    }
    read = (UINTN)bytes;
    status = slot->file->Read(slot->file, &read, dst);
    if (status != EFI_SUCCESS && status != EFI_BUFFER_TOO_SMALL) {
        return -1;
    }
    return (int64_t)read;
}

int64_t fnaf_file_write(int handle, const void *src, size_t bytes, uint64_t offset) {
    fnaf_file_slot *slot;
    EFI_STATUS     status;
    UINTN          written = 0;

    if (handle < 0 || handle >= FNAF_FILE_MAX_OPEN) {
        return -1;
    }
    slot = &g_slots[handle];
    if (!slot->in_use || slot->file == NULL) {
        return -1;
    }
    if (!g_writable) {
        return -1;
    }
    if (bytes == 0u) {
        return 0;
    }

    status = slot->file->SetPosition(slot->file, (UINT64)offset);
    if (status != EFI_SUCCESS) {
        return -1;
    }
    written = (UINTN)bytes;
    status = slot->file->Write(slot->file, &written, (VOID *)(uintptr_t)src);
    if (status != EFI_SUCCESS) {
        return -1;
    }
    return (int64_t)written;
}

void fnaf_file_close(int handle) {
    fnaf_file_slot *slot;

    if (handle < 0 || handle >= FNAF_FILE_MAX_OPEN) {
        return;
    }
    slot = &g_slots[handle];
    if (slot->in_use && slot->file != NULL) {
        slot->file->Close(slot->file);
    }
    slot->file = NULL;
    slot->in_use = 0;
}
