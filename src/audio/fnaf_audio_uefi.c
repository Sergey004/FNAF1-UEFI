/*
 * fnaf_audio_uefi.c - the UEFI audio layer.
 *
 * Ported from the reference project's AudioSystem. Uses EFI_AUDIO_IO_PROTOCOL
 * from AudioDxe (OpenCore) to play PCM16 stereo audio.
 *
 * The mixer produces stereo PCM16 frames at the device sample rate; this
 * layer submits them to the firmware audio protocol asynchronously.
 *
 * If EFI_AUDIO_IO_PROTOCOL is missing, the game runs silently and says so
 * in the log.
 */
#include <Uefi.h>

#include "fnaf_audio_uefi.h"
#include "fnaf_mixer.h"

#include <stdint.h>

#include "../platform/uefi/fnaf_uefi.h"
#include "../../core/include/fnaf_libc.h"

typedef struct {
    EFI_AUDIO_IO_PROTOCOL  *audio_io;
    EFI_AUDIO_IO_PROTOCOL_PORT  *output_ports;
    UINTN                    output_ports_count;
    UINT64                   output_index_mask;
    int                      initialized;
} fnaf_audio_uefi_state;

static fnaf_audio_uefi_state g_audio;

static int fnaf_audio_uefi_select_output(void) {
    EFI_STATUS status;
    UINTN i;

    if (g_audio.audio_io == NULL) {
        return 0;
    }

    status = g_audio.audio_io->GetOutputs(g_audio.audio_io,
        &g_audio.output_ports, &g_audio.output_ports_count);
    if (status != EFI_SUCCESS || g_audio.output_ports_count == 0) {
        return 0;
    }

    /*
     * Prefer speaker output, fall back to headphones, then whatever is
     * available.
     */
    g_audio.output_index_mask = 0;
    for (i = 0; i < g_audio.output_ports_count; i++) {
        if (g_audio.output_ports[i].Type == EfiAudioIoTypeOutput) {
            switch (g_audio.output_ports[i].Device) {
            case EfiAudioIoDeviceSpeaker:
                g_audio.output_index_mask |= (UINT64)1 << i;
                break;
            case EfiAudioIoDeviceHeadphones:
                if (g_audio.output_index_mask == 0) {
                    g_audio.output_index_mask |= (UINT64)1 << i;
                }
                break;
            case EfiAudioIoDeviceLine:
            case EfiAudioIoDeviceHdmi:
            case EfiAudioIoDeviceOther:
                if (g_audio.output_index_mask == 0) {
                    g_audio.output_index_mask |= (UINT64)1 << i;
                }
                break;
            default:
                break;
            }
        }
    }

    return g_audio.output_index_mask != 0;
}

EFI_STATUS fnaf_audio_uefi_init(void) {
    EFI_STATUS status;

    fnaf_memset(&g_audio, 0, sizeof(g_audio));

    status = g_fnaf_bs->LocateProtocol(&gEfiAudioIoProtocolGuid, NULL,
        (VOID **)&g_audio.audio_io);
    if (status != EFI_SUCCESS) {
        return EFI_NOT_FOUND;
    }

    if (!fnaf_audio_uefi_select_output()) {
        return EFI_NOT_FOUND;
    }

    /* Setup playback: stereo PCM16 at the device sample rate. */
    {
        UINTN delay = 0;
        status = g_audio.audio_io->SetupPlayback(g_audio.audio_io,
            g_audio.output_index_mask, 0,  /* gain: 0 dB */
            EfiAudioIoFreq48kHz, EfiAudioIoBits16, 2, delay);
        if (status != EFI_SUCCESS) {
            return status;
        }
    }

    g_audio.initialized = 1;
    return EFI_SUCCESS;
}

int fnaf_audio_uefi_available(void) {
    return g_audio.initialized;
}

void fnaf_audio_uefi_submit(const int16_t *samples, uint32_t frames) {
    EFI_STATUS status;

    if (!g_audio.initialized || samples == NULL || frames == 0) {
        return;
    }

    status = g_audio.audio_io->StartPlaybackAsync(g_audio.audio_io,
        (VOID *)samples, frames * 4, 0, NULL, NULL);
    if (status != EFI_SUCCESS) {
        /* If the device is busy, drop the block rather than block. */
    }
}

uint32_t fnaf_audio_uefi_sample_rate(void) {
    return g_audio.initialized ? 48000u : 0u;
}

void fnaf_audio_uefi_shutdown(void) {
    if (g_audio.audio_io != NULL && g_audio.initialized) {
        g_audio.audio_io->StopPlayback(g_audio.audio_io);
    }
    g_audio.initialized = 0;
    g_audio.output_ports = NULL;
    g_audio.output_ports_count = 0;
    g_audio.output_index_mask = 0;
    g_audio.audio_io = NULL;
}
