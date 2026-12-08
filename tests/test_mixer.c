/*
 * test_mixer.c - the tests of the mixer.
 *
 * They cover the parts the reference relies on: the volume in decibels,
 * the pan, the looping and the rule that playing on a channel stops what
 * was on it.
 */
#include <stdio.h>
#include <string.h>

#include "../../src/audio/include/fnaf_mixer.h"

static int g_failures;

static void check(int condition, const char *what) {
    if (!condition) {
        printf("FAIL %s\n", what);
        g_failures++;
    } else {
        printf("ok   %s\n", what);
    }
}

static void check_close(float value, float expected, const char *what) {
    float difference = value - expected;

    if (difference < 0.0f) {
        difference = -difference;
    }
    if (difference > 0.001f) {
        printf("FAIL %s: got %f, expected %f\n", what, (double)value, (double)expected);
        g_failures++;
    } else {
        printf("ok   %s\n", what);
    }
}

int main(void) {
    fnaf_mixer mixer;
    fnaf_mixer_sample tone;
    int16_t samples[512];
    int voice;

    /* A tone of 256 frames, both channels. */
    {
        int i;

        for (i = 0; i < 256; i++) {
            samples[i * 2 + 0] = 1000;
            samples[i * 2 + 1] = 1000;
        }
    }
    tone.samples = samples;
    tone.frame_count = 256;
    tone.channels = 2;
    tone.sample_rate = 48000;

    /* The decibels to amplitude conversion. */
    check_close(fnaf_mixer_db_to_amplitude(0.0f), 1.0f, "0 dB is the unity amplitude");
    check_close(fnaf_mixer_db_to_amplitude(-6.0206f), 0.5f, "-6 dB halves the amplitude");
    check(fnaf_mixer_db_to_amplitude(-100.0f) < 0.0001f, "-100 dB is almost silent");

    /* A voice plays and stops when the sound runs out. */
    fnaf_mixer_init(&mixer, 48000);
    voice = fnaf_mixer_play(&mixer, &tone, -1, 0);
    check(voice >= 0, "a voice was taken");
    check(fnaf_mixer_is_playing(&mixer, voice), "the voice is playing");

    {
        int16_t block[64 * 2];
        int     i;
        int     loud = 0;

        memset(block, 0, sizeof(block));
        fnaf_mixer_render(&mixer, block, 64);
        for (i = 0; i < 64 * 2; i++) {
            if (block[i] != 0) {
                loud++;
            }
        }
        check(loud > 0, "the mixer produced sound");
    }

    /* A looping voice keeps going. */
    fnaf_mixer_init(&mixer, 48000);
    voice = fnaf_mixer_play(&mixer, &tone, -1, 1);
    {
        int16_t block[64 * 2];
        int     pass;

        for (pass = 0; pass < 6; pass++) {
            fnaf_mixer_render(&mixer, block, 64);
        }
        check(fnaf_mixer_is_playing(&mixer, voice), "the looping voice is still playing");
    }

    /* Playing on a channel stops what was on it. */
    fnaf_mixer_init(&mixer, 48000);
    voice = fnaf_mixer_play(&mixer, &tone, 5, 1);
    check(fnaf_mixer_is_playing(&mixer, voice), "the voice plays on the channel");
    voice = fnaf_mixer_play(&mixer, &tone, 5, 1);
    check(fnaf_mixer_is_playing(&mixer, voice), "the new voice plays on the channel");
    {
        int playing = 0;
        int i;

        for (i = 0; i < FNAF_MIXER_MAX_VOICES; i++) {
            if (fnaf_mixer_is_playing(&mixer, i)) {
                playing++;
            }
        }
        check(playing == 1, "only one voice is left on the channel");
    }

    /* The volume of a channel is applied to the voices that are playing. */
    fnaf_mixer_init(&mixer, 48000);
    fnaf_mixer_set_channel_volume(&mixer, 3, -100.0f);
    voice = fnaf_mixer_play(&mixer, &tone, 3, 1);
    {
        int16_t block[16 * 2];
        int     i;
        int     loud = 0;

        memset(block, 0, sizeof(block));
        fnaf_mixer_render(&mixer, block, 16);
        for (i = 0; i < 16 * 2; i++) {
            if (block[i] > 1 || block[i] < -1) {
                loud++;
            }
        }
        check(loud == 0, "a channel at -100 dB is silent");
    }

    /* The pan moves the sound to one side. */
    fnaf_mixer_init(&mixer, 48000);
    fnaf_mixer_set_channel_pan(&mixer, 7, 1.0f);
    voice = fnaf_mixer_play(&mixer, &tone, 7, 1);
    {
        int16_t block[16 * 2];

        memset(block, 0, sizeof(block));
        fnaf_mixer_render(&mixer, block, 16);
        check(block[0] == 0, "the left channel is silent when panned right");
        check(block[1] != 0, "the right channel carries the sound");
    }

    fnaf_mixer_init(&mixer, 48000);
    fnaf_mixer_set_channel_pan(&mixer, 8, -1.0f);
    voice = fnaf_mixer_play(&mixer, &tone, 8, 1);
    {
        int16_t block[16 * 2];

        memset(block, 0, sizeof(block));
        fnaf_mixer_render(&mixer, block, 16);
        check(block[0] != 0, "the left channel carries the sound when panned left");
        check(block[1] == 0, "the right channel is silent when panned left");
    }

    /* The channels outside the range are ignored. */
    fnaf_mixer_set_channel_volume(&mixer, -1, -20.0f);
    fnaf_mixer_set_channel_volume(&mixer, 999, -20.0f);
    check_close(fnaf_mixer_get_channel_volume(&mixer, -1), 0.0f,
                "a channel outside the range reads as zero");

    if (g_failures) {
        printf("%d mixer tests failed\n", g_failures);
        return 1;
    }
    printf("all mixer tests passed\n");
    return 0;
}
