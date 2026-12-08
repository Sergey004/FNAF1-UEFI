/*
 * fnaf_guids.c - the protocol GUIDs this project uses.
 *
 * In a normal EDK2 module the GUID symbols come from the AutoGen.c file
 * that the EDK2 build system generates, or from the MdePkg library. This
 * freestanding build has neither, so the handful of GUIDs the game needs
 * are defined here from their published values.
 *
 * The values are part of the UEFI specification and are stable.
 */
#include <Uefi.h>

#include <Protocol/AbsolutePointer.h>
#include <Protocol/GraphicsOutput.h>
#include <Protocol/LoadedImage.h>
#include <Protocol/SimpleFileSystem.h>
#include <Protocol/SimplePointer.h>
#include <Protocol/SimpleTextInEx.h>

EFI_GUID gEfiLoadedImageProtocolGuid =
    { 0x5B1B31A1, 0x9562, 0x11d2, { 0x8E, 0x3F, 0x00, 0xA0, 0xC9, 0x69, 0x72, 0x3B } };

EFI_GUID gEfiSimpleFileSystemProtocolGuid =
    { 0x964E5B22, 0x6459, 0x11D2, { 0x8E, 0x39, 0x00, 0xA0, 0xC9, 0x69, 0x72, 0x3B } };

EFI_GUID gEfiGraphicsOutputProtocolGuid =
    { 0x9042A9DE, 0x23DC, 0x4A38, { 0x96, 0xFB, 0x7A, 0xDE, 0xD0, 0x80, 0x51, 0x6A } };

EFI_GUID gEfiSimpleTextInputExProtocolGuid =
    { 0xDD9E7534, 0x7762, 0x4698, { 0x8C, 0x14, 0xF5, 0x85, 0x17, 0xA6, 0x25, 0xAA } };

EFI_GUID gEfiAbsolutePointerProtocolGuid =
    { 0x8D59D32B, 0xC655, 0x4AE9, { 0x9B, 0x15, 0xF2, 0x59, 0x04, 0x99, 0x2A, 0x43 } };

/* EFI_PCI_IO_PROTOCOL_GUID — from the UEFI specification. */
EFI_GUID gEfiPciIoProtocolGuid =
    { 0x4CF5B2AB, 0x21CB, 0x4A1C, { 0x9D, 0xDF, 0xFE, 0xCA, 0x11, 0xEA, 0x9C, 0xE7 } };

EFI_GUID gEfiSimplePointerProtocolGuid =
    { 0x31878C87, 0x0B75, 0x11D5, { 0x9A, 0x4F, 0x00, 0xA0, 0xC9, 0x69, 0x72, 0x3B } };

EFI_GUID gEfiRngProtocolGuid =
    { 0x3152BCA5, 0xEADE, 0x433D, { 0x86, 0x2E, 0xC0, 0x1C, 0xDC, 0x29, 0x1F, 0x44 } };

EFI_GUID gEfiAudioIoProtocolGuid =
    { 0x22266891, 0x2032, 0x4BAE, { 0xB7, 0xB5, 0x43, 0x74, 0xE7, 0x32, 0x09, 0x49 } };

/*
 * The MSVC C runtime defines this symbol to mark the presence of floating
 * point initialisation. A freestanding build has no CRT, but the compiler
 * still emits a reference to it, so it is defined here.
 */
int _fltused = 0;
