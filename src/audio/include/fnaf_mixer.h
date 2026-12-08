/*
 * fnaf_mixer.h - the sound mixer.
 *
 * Ported from the reference project's AudioSystem. The model is the same:
 *
 *   - 16 voices. Every voice plays one decoded sound; when all of them are
 *     busy, the first one is stolen.
 *   - 32 channels. A channel has a volume in decibels and a pan. Playing
 *     on a channel stops whatever was on it, the way the original's
 *     Clickteam engine does it.
 *   - The volume of a channel is converted from decibels into an
 *     amplitude, and the pan becomes a stereo matrix.
 */
#ifndef FNAF_MIXER_H
#define FNAF_MIXER_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FNAF_MIXER_MAX_VOICES   16
#define FNAF_MIXER_MAX_CHANNELS 32

/* A decoded sound: 16-bit samples, one or two channels. */
typedef struct {
    const int16_t *samples;
    uint32_t       frame_count;   /* the number of sample frames */
    uint32_t       channels;
    uint32_t       sample_rate;
} fnaf_mixer_sample;

/* One playing voice. */
typedef struct {
    int                 used;
    const fnaf_mixer_sample *sample;
    uint32_t            position;   /* the current frame */
    int                 looping;
    int                 channel;    /* -1 when the voice is free */
    float               pan;        /* the pan of the channel */
    float               volume;     /* the amplitude of the channel */
} fnaf_mixer_voice;

typedef struct {
    fnaf_mixer_voice voices[FNAF_MIXER_MAX_VOICES];
    float            channel_volume_db[FNAF_MIXER_MAX_CHANNELS];
    float            channel_pan[FNAF_MIXER_MAX_CHANNELS];
    uint32_t         sample_rate;
} fnaf_mixer;

/* Set the mixer up. */
void fnaf_mixer_init(fnaf_mixer *mixer, uint32_t sample_rate);

/*
 * Play a sound.
 *
 * `channel` is -1 for a sound that is not tied to a channel, or the number
 * of the channel otherwise. Playing on a channel stops the voices that are
 * already on it. Returns the voice, or -1 if the sound could not be played.
 */
int fnaf_mixer_play(fnaf_mixer *mixer, const fnaf_mixer_sample *sample,
                    int channel, int looping);

/* Stop a voice, or every voice on a channel. */
void fnaf_mixer_stop_voice(fnaf_mixer *mixer, int voice);
void fnaf_mixer_stop_channel(fnaf_mixer *mixer, int channel);
void fnaf_mixer_stop_all(fnaf_mixer *mixer);

/* Is a voice still playing? */
int fnaf_mixer_is_playing(const fnaf_mixer *mixer, int voice);

/* The volume of a channel in decibels, from -100 to 0. */
void fnaf_mixer_set_channel_volume(fnaf_mixer *mixer, int channel, float decibels);
float fnaf_mixer_get_channel_volume(const fnaf_mixer *mixer, int channel);

/* The pan of a channel, from -1 to 1. */
void fnaf_mixer_set_channel_pan(fnaf_mixer *mixer, int channel, float pan);
float fnaf_mixer_get_channel_pan(const fnaf_mixer *mixer, int channel);

/*
 * Mix the voices into a block of stereo samples.
 *
 * The block holds `frames` sample frames. The mixer writes 16-bit
 * interleaved stereo.
 */
void fnaf_mixer_render(fnaf_mixer *mixer, int16_t *output, uint32_t frames);

/* Convert decibels into an amplitude, the way the reference does. */
float fnaf_mixer_db_to_amplitude(float decibels);

#ifdef __cplusplus
}
#endif

#endif /* FNAF_MIXER_H */
