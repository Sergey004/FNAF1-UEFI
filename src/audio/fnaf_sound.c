/*
 * fnaf_sound.c - sound loading and playback from the pak container.
 *
 * Sounds are loaded from fnaf1.pak, normalised to PCM16 (the same way the
 * reference project does it), and cached so that repeated playback does not
 * re-read from disk.
 */
#include "include/fnaf_sound.h"

#include "../../core/include/fnaf_libc.h"
#include "../platform/platform.h"

void fnaf_sound_cache_init(fnaf_sound_cache *cache) {
    int i;
    if (cache == NULL) {
        return;
    }
    for (i = 0; i < FNAF_SOUND_CACHE_MAX; i++) {
        cache->cache[i] = NULL;
    }
    cache->count = 0;
}

/* Find a sound in the cache by name. */
static const fnaf_sound *fnaf_sound_cache_find(const fnaf_sound_cache *cache,
                                                const char *name) {
    int i;
    for (i = 0; i < cache->count; i++) {
        if ((cache->cache[i] != NULL) &&
            (fnaf_strcmp(cache->cache[i]->name, name) == 0)) {
            return cache->cache[i];
        }
    }
    return NULL;
}

const fnaf_sound *fnaf_sound_load(fnaf_sound_cache *cache, fnaf_pak *pak,
                                  const char *name) {
    const fnaf_pak_sound *entry;
    const fnaf_sound *cached;
    fnaf_sound *snd;
    uint32_t sample_rate;
    uint32_t channels;
    int64_t bytes_written;
    uint32_t pcm_bytes;

    if ((cache == NULL) || (pak == NULL) || (name == NULL)) {
        return NULL;
    }

    /* Already in cache? */
    cached = fnaf_sound_cache_find(cache, name);
    if (cached != NULL) {
        return cached;
    }

    /* Find the sound in the pak. */
    entry = fnaf_pak_find_sound(pak, name);
    if (entry == NULL) {
        return NULL;
    }

    /* Decode the sound from the pak into PCM16. */
    pcm_bytes = entry->data_size;
    if (pcm_bytes == 0u) {
        return NULL;
    }

    /* Allocate the sound structure. */
    snd = (fnaf_sound *)fnaf_platform_alloc((size_t)sizeof(fnaf_sound));
    if (snd == NULL) {
        return NULL;
    }
    fnaf_memset(snd, 0, sizeof(*snd));

    snd->name = name;
    snd->frame_count = 0u;
    snd->channels = 0u;
    snd->sample_rate = 0u;

    /* Load the sound data as PCM16 (stereo or mono). */
    {
        uint8_t *raw = (uint8_t *)fnaf_platform_alloc(pcm_bytes);
        if (raw == NULL) {
            fnaf_platform_free(snd);
            return NULL;
        }

        bytes_written = fnaf_pak_load_sound(pak, entry, raw, pcm_bytes,
                                            &sample_rate, &channels);
        if (bytes_written < 0) {
            fnaf_platform_free(raw);
            fnaf_platform_free(snd);
            return NULL;
        }

        /* The sound data is now raw PCM16 little-endian, stereo or mono. */
        snd->pcm = (int16_t *)(void *)raw;
        snd->frame_count = (uint32_t)(bytes_written / (channels * 2u));
        snd->channels = channels;
        snd->sample_rate = sample_rate;

        /* Fill the mixer view. */
        snd->sample.samples = snd->pcm;
        snd->sample.frame_count = snd->frame_count;
        snd->sample.channels = snd->channels;
        snd->sample.sample_rate = snd->sample_rate;
    }

    /* Insert into cache if there is room. */
    if (cache->count < FNAF_SOUND_CACHE_MAX) {
        cache->cache[cache->count] = snd;
        cache->count++;
    }

    return snd;
}

int fnaf_sound_play(fnaf_mixer *mixer, const fnaf_sound *sound, int channel,
                    int looping) {
    if ((mixer == NULL) || (sound == NULL)) {
        return -1;
    }
    return fnaf_mixer_play(mixer, &sound->sample, channel, looping);
}

void fnaf_sound_stop_channel(fnaf_mixer *mixer, int channel) {
    fnaf_mixer_stop_channel(mixer, channel);
}

void fnaf_sound_stop_all(fnaf_mixer *mixer) {
    fnaf_mixer_stop_all(mixer);
}

void fnaf_sound_cache_shutdown(fnaf_sound_cache *cache) {
    int i;
    if (cache == NULL) {
        return;
    }
    for (i = 0; i < cache->count; i++) {
        if (cache->cache[i] != NULL) {
            fnaf_platform_free(cache->cache[i]->pcm);
            fnaf_platform_free(cache->cache[i]);
            cache->cache[i] = NULL;
        }
    }
    cache->count = 0;
}
