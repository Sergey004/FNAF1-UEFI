/*
 * fnaf_mixer.c - the sound mixer.
 *
 * Ported from the reference project's AudioSystem.cpp.
 */
#include "include/fnaf_mixer.h"

#include <stddef.h>

/* The conversion the reference uses: 10^(dB/20). */
float fnaf_mixer_db_to_amplitude(float decibels) {
    /* The reference calls pow(10, dB * 0.05). The exponent is small, so
     * the series of exp() is enough and avoids a libm in the UEFI build. */
    float exponent = decibels * 0.05f;
    float term = 1.0f;
    float sum = 1.0f;
    int    i;

    if (exponent > 0.0f) {
        /* 10^x = sum (x*ln10)^n / n! */
        float scaled = exponent * 2.302585093f;

        for (i = 1; i < 12; i++) {
            term *= scaled / (float)i;
            sum += term;
        }
    } else {
        /* 10^-x = 1 / 10^x */
        float scaled = -exponent * 2.302585093f;

        for (i = 1; i < 12; i++) {
            term *= scaled / (float)i;
            sum += term;
        }
        sum = 1.0f / sum;
    }

    return sum;
}

void fnaf_mixer_init(fnaf_mixer *mixer, uint32_t sample_rate) {
    int i;

    for (i = 0; i < FNAF_MIXER_MAX_VOICES; i++) {
        mixer->voices[i].used = 0;
        mixer->voices[i].sample = NULL;
        mixer->voices[i].position = 0;
        mixer->voices[i].looping = 0;
        mixer->voices[i].channel = -1;
        mixer->voices[i].pan = 0.0f;
        mixer->voices[i].volume = 1.0f;
    }
    for (i = 0; i < FNAF_MIXER_MAX_CHANNELS; i++) {
        mixer->channel_volume_db[i] = 0.0f;
        mixer->channel_pan[i] = 0.0f;
    }
    mixer->sample_rate = sample_rate;
}

int fnaf_mixer_play(fnaf_mixer *mixer, const fnaf_mixer_sample *sample,
                    int channel, int looping) {
    int voice = -1;
    int i;

    if ((mixer == NULL) || (sample == NULL)) {
        return -1;
    }

    /* Playing on a channel stops whatever was on it. */
    if ((channel >= 0) && (channel < FNAF_MIXER_MAX_CHANNELS)) {
        fnaf_mixer_stop_channel(mixer, channel);
    }

    for (i = 0; i < FNAF_MIXER_MAX_VOICES; i++) {
        if (!mixer->voices[i].used) {
            voice = i;
            break;
        }
    }
    if (voice < 0) {
        /* Every voice is busy: steal the first one, as the reference does. */
        voice = 0;
    }

    mixer->voices[voice].used = 1;
    mixer->voices[voice].sample = sample;
    mixer->voices[voice].position = 0;
    mixer->voices[voice].looping = looping;
    mixer->voices[voice].channel = channel;
    mixer->voices[voice].pan = 0.0f;
    mixer->voices[voice].volume = 1.0f;

    if ((channel >= 0) && (channel < FNAF_MIXER_MAX_CHANNELS)) {
        mixer->voices[voice].pan = mixer->channel_pan[channel];
        mixer->voices[voice].volume = fnaf_mixer_db_to_amplitude(mixer->channel_volume_db[channel]);
    }

    return voice;
}

void fnaf_mixer_stop_voice(fnaf_mixer *mixer, int voice) {
    if ((mixer == NULL) || (voice < 0) || (voice >= FNAF_MIXER_MAX_VOICES)) {
        return;
    }
    mixer->voices[voice].used = 0;
    mixer->voices[voice].sample = NULL;
    mixer->voices[voice].channel = -1;
}

void fnaf_mixer_stop_channel(fnaf_mixer *mixer, int channel) {
    int i;

    if ((mixer == NULL) || (channel < 0)) {
        return;
    }
    for (i = 0; i < FNAF_MIXER_MAX_VOICES; i++) {
        if (mixer->voices[i].used && (mixer->voices[i].channel == channel)) {
            mixer->voices[i].used = 0;
            mixer->voices[i].sample = NULL;
            mixer->voices[i].channel = -1;
        }
    }
}

void fnaf_mixer_stop_all(fnaf_mixer *mixer) {
    int i;

    if (mixer == NULL) {
        return;
    }
    for (i = 0; i < FNAF_MIXER_MAX_VOICES; i++) {
        mixer->voices[i].used = 0;
        mixer->voices[i].sample = NULL;
        mixer->voices[i].channel = -1;
    }
}

int fnaf_mixer_is_playing(const fnaf_mixer *mixer, int voice) {
    if ((mixer == NULL) || (voice < 0) || (voice >= FNAF_MIXER_MAX_VOICES)) {
        return 0;
    }
    return mixer->voices[voice].used;
}

void fnaf_mixer_set_channel_volume(fnaf_mixer *mixer, int channel, float decibels) {
    if ((mixer == NULL) || (channel < 0) || (channel >= FNAF_MIXER_MAX_CHANNELS)) {
        return;
    }
    if (decibels < -100.0f) {
        decibels = -100.0f;
    }
    if (decibels > 0.0f) {
        decibels = 0.0f;
    }
    mixer->channel_volume_db[channel] = decibels;

    /* The new volume applies to the voices that are already playing. */
    {
        float amplitude = fnaf_mixer_db_to_amplitude(decibels);
        int   i;

        for (i = 0; i < FNAF_MIXER_MAX_VOICES; i++) {
            if (mixer->voices[i].used && (mixer->voices[i].channel == channel)) {
                mixer->voices[i].volume = amplitude;
            }
        }
    }
}

float fnaf_mixer_get_channel_volume(const fnaf_mixer *mixer, int channel) {
    if ((mixer == NULL) || (channel < 0) || (channel >= FNAF_MIXER_MAX_CHANNELS)) {
        return 0.0f;
    }
    return mixer->channel_volume_db[channel];
}

void fnaf_mixer_set_channel_pan(fnaf_mixer *mixer, int channel, float pan) {
    if ((mixer == NULL) || (channel < 0) || (channel >= FNAF_MIXER_MAX_CHANNELS)) {
        return;
    }
    if (pan < -1.0f) {
        pan = -1.0f;
    }
    if (pan > 1.0f) {
        pan = 1.0f;
    }
    mixer->channel_pan[channel] = pan;

    {
        int i;

        for (i = 0; i < FNAF_MIXER_MAX_VOICES; i++) {
            if (mixer->voices[i].used && (mixer->voices[i].channel == channel)) {
                mixer->voices[i].pan = pan;
            }
        }
    }
}

float fnaf_mixer_get_channel_pan(const fnaf_mixer *mixer, int channel) {
    if ((mixer == NULL) || (channel < 0) || (channel >= FNAF_MIXER_MAX_CHANNELS)) {
        return 0.0f;
    }
    return mixer->channel_pan[channel];
}

void fnaf_mixer_render(fnaf_mixer *mixer, int16_t *output, uint32_t frames) {
    uint32_t frame;
    int      voice;

    if ((mixer == NULL) || (output == NULL)) {
        return;
    }

    for (frame = 0u; frame < frames; frame++) {
        int32_t left = 0;
        int32_t right = 0;

        for (voice = 0; voice < FNAF_MIXER_MAX_VOICES; voice++) {
            fnaf_mixer_voice *slot = &mixer->voices[voice];
            const fnaf_mixer_sample *sample;
            int32_t sample_left;
            int32_t sample_right;
            float   gain_left;
            float   gain_right;

            if (!slot->used || (slot->sample == NULL)) {
                continue;
            }
            sample = slot->sample;

            if (slot->position >= sample->frame_count) {
                if (slot->looping && (sample->frame_count > 0u)) {
                    slot->position = 0u;
                } else {
                    slot->used = 0;
                    slot->sample = NULL;
                    slot->channel = -1;
                    continue;
                }
            }

            if (sample->channels == 2u) {
                sample_left = sample->samples[slot->position * 2u];
                sample_right = sample->samples[slot->position * 2u + 1u];
            } else {
                sample_left = sample->samples[slot->position];
                sample_right = sample_left;
            }

            /*
             * The pan of the reference: the left and the right gains, so
             * that the centre keeps the level.
             */
            if (slot->pan < 0.0f) {
                gain_left = 1.0f;
                gain_right = 1.0f + slot->pan;
            } else {
                gain_left = 1.0f - slot->pan;
                gain_right = 1.0f;
            }

            left += (int32_t)((float)sample_left * gain_left * slot->volume);
            right += (int32_t)((float)sample_right * gain_right * slot->volume);

            slot->position++;
        }

        if (left > 32767) {
            left = 32767;
        }
        if (left < -32768) {
            left = -32768;
        }
        if (right > 32767) {
            right = 32767;
        }
        if (right < -32768) {
            right = -32768;
        }

        output[frame * 2u + 0u] = (int16_t)left;
        output[frame * 2u + 1u] = (int16_t)right;
    }
}
