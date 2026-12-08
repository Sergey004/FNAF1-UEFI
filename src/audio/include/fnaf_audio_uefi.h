/*
 * fnaf_audio_uefi.h - the UEFI audio layer.
 *
 * The reference project's AudioSystem uses XAudio2: 16 voices, 32 channels,
 * volume in dB and pan. The UEFI backend exposes EFI_AUDIO_IO_PROTOCOL
 * (from AudioDxe in OpenCore) and plays PCM through it.
 *
 * If the protocol is missing, the game runs silently and says so in the log.
 */
#ifndef FNAF_AUDIO_UEFI_H
#define FNAF_AUDIO_UEFI_H

#include <Uefi.h>

#include <Acidanthera/Protocol/AudioIo.h>

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Locate EFI_AUDIO_IO_PROTOCOL and start submitting audio.
 *
 * Returns EFI_SUCCESS if the protocol was found and the mixer was started,
 * or EFI_NOT_FOUND if there is no audio device. The game continues without
 * sound in that case.
 */
EFI_STATUS fnaf_audio_uefi_init(void);

/* 1 if an audio device is available. */
int fnaf_audio_uefi_available(void);

/* Submit a block of stereo PCM16 frames to the audio device. */
void fnaf_audio_uefi_submit(const int16_t *samples, uint32_t frames);

/* Device sample rate. */
uint32_t fnaf_audio_uefi_sample_rate(void);

/* Stop all voices and release the protocol. */
void fnaf_audio_uefi_shutdown(void);

#ifdef __cplusplus
}
#endif

#endif /* FNAF_AUDIO_UEFI_H */
