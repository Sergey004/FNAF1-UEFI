/*
 * fnaf_uefi_global.c - the UEFI globals and the device path helper.
 */
#include "fnaf_uefi.h"

#include <Protocol/DevicePath.h>

#include <stdint.h>

EFI_SYSTEM_TABLE  *g_fnaf_st;
EFI_BOOT_SERVICES *g_fnaf_bs;
EFI_HANDLE         g_fnaf_image_handle;

/*
 * The length of a device path node, read from its two-byte Length field.
 * UEFI 2.11 stores the length as two separate bytes rather than a UINT16.
 */
static UINTN fnaf_node_length(EFI_DEVICE_PATH_PROTOCOL *node) {
    return (UINTN)node->Length[0] | ((UINTN)node->Length[1] << 8);
}

/*
 * Walk the device path and find the file path node.
 *
 * The node is a MEDIA_DEVICE_PATH with the FILE_PATH subtype; its PathName
 * field is a NUL-terminated CHAR16 string.
 */
UINTN fnaf_device_path_to_file_path(EFI_DEVICE_PATH_PROTOCOL *device_path,
                                    CHAR16 *out, UINTN out_chars) {
    EFI_DEVICE_PATH_PROTOCOL *node;

    if (device_path == NULL || out == NULL || out_chars == 0u) {
        return 0u;
    }

    for (node = device_path; node->Type != 0x7Fu; ) {
        UINTN length = fnaf_node_length(node);

        if (length < sizeof(EFI_DEVICE_PATH_PROTOCOL)) {
            break;
        }

        if ((node->Type == MEDIA_DEVICE_PATH) && (node->SubType == MEDIA_FILEPATH_DP)) {
            CHAR16 *text = (CHAR16 *)(void *)((uint8_t *)node + sizeof(EFI_DEVICE_PATH_PROTOCOL));
            UINTN   count = 0u;

            while ((text[count] != L'\0') && (count + 1u < out_chars)) {
                out[count] = text[count];
                count++;
            }
            out[count] = L'\0';
            return count;
        }

        node = (EFI_DEVICE_PATH_PROTOCOL *)((uint8_t *)node + length);
    }

    out[0] = L'\0';
    return 0u;
}
