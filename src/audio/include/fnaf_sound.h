/*
 * fnaf_sound.h - sound loading and playback from the pak container.
 *
 * Loads sounds from fnaf1.pak, normalises them to PCM16, and plays them
 * through the mixer. Sounds are cached so that repeated playback does not
 * re-read from disk.
 */
#ifndef FNAF_SOUND_H
#define FNAF_SOUND_H

#include <stdint.h>
#include "fnaf_mixer.h"
#include "../../core/include/fnaf_pak.h"

#ifdef __cplusplus
extern "C" {
#endif

/* A sound loaded from the pak, with its metadata. */
typedef struct {
    const char *name;          /* the name used to look up the sound in the pak */
    int16_t    *pcm;           /* decoded PCM16 samples (interleaved stereo) */
    uint32_t    frame_count;   /* number of sample frames */
    uint32_t    channels;      /* number of channels (1 or 2) */
    uint32_t    sample_rate;   /* sample rate in Hz */
    fnaf_mixer_sample sample;  /* view suitable for the mixer */
} fnaf_sound;

/* Sound cache. */
#define FNAF_SOUND_CACHE_MAX 32

typedef struct {
    fnaf_sound  *cache[FNAF_SOUND_CACHE_MAX];
    int         count;
} fnaf_sound_cache;

/* Initialise the sound cache. */
void fnaf_sound_cache_init(fnaf_sound_cache *cache);

/* Load a sound by name from the pak. Returns NULL if not found. */
const fnaf_sound *fnaf_sound_load(fnaf_sound_cache *cache, fnaf_pak *pak,
                                  const char *name);

/* Play a sound on the given channel (-1 = no channel). Returns voice. */
int fnaf_sound_play(fnaf_mixer *mixer, const fnaf_sound *sound, int channel,
                    int looping);

/* Stop every sound on a channel. */
void fnaf_sound_stop_channel(fnaf_mixer *mixer, int channel);

/* Stop all sounds. */
void fnaf_sound_stop_all(fnaf_mixer *mixer);

/* Shutdown the sound cache, freeing all loaded sounds. */
void fnaf_sound_cache_shutdown(fnaf_sound_cache *cache);

#ifdef __cplusplus
}
#endif

#endif /* FNAF_SOUND_H */
