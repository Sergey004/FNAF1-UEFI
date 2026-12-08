/*
 * host_main.c - the headless host runner.
 *
 * Runs the game loop without a window, optionally writing PPM frames and a
 * WAV file, and replaying a scripted input sequence. This is what the tests
 * use to exercise the renderer and the mixer.
 *
 * Usage: fnaf_host [--frames N] [--ppm FILE] [--wav FILE] [--script FILE]
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../core/include/fnaf_game.h"
#include "../../core/include/fnaf_loop.h"
#include "../../platform/platform.h"
#include "fnaf_host.h"

#define MAX_SCRIPT_STEPS 4096

static fnaf_host_input_script g_script[MAX_SCRIPT_STEPS];
static uint32_t              g_script_length;

/*
 * The script format is one event per line:
 *   <frame> <key> <pressed>
 * where key is a number from the fnaf_key enum.
 */
static int fnaf_host_load_script(const char *path) {
    FILE *file = fopen(path, "r");
    char  line[256];

    if (file == NULL) {
        return -1;
    }

    while ((fgets(line, sizeof(line), file) != NULL) && (g_script_length < MAX_SCRIPT_STEPS)) {
        unsigned long frame;
        int           key;
        int           pressed;

        if (sscanf(line, "%lu %d %d", &frame, &key, &pressed) == 3) {
            g_script[g_script_length].frame = (uint64_t)frame;
            g_script[g_script_length].key = (fnaf_key)key;
            g_script[g_script_length].pressed = pressed;
            g_script_length++;
        }
    }

    fclose(file);
    return 0;
}

int main(int argc, char **argv) {
    int   frames = 0;
    const char *ppm_path = NULL;
    const char *wav_path = NULL;
    const char *script_path = NULL;
    int   i;

    for (i = 1; i < argc; i++) {
        if ((strcmp(argv[i], "--frames") == 0) && (i + 1 < argc)) {
            frames = atoi(argv[++i]);
        } else if ((strcmp(argv[i], "--ppm") == 0) && (i + 1 < argc)) {
            ppm_path = argv[++i];
        } else if ((strcmp(argv[i], "--wav") == 0) && (i + 1 < argc)) {
            wav_path = argv[++i];
        } else if ((strcmp(argv[i], "--script") == 0) && (i + 1 < argc)) {
            script_path = argv[++i];
        } else {
            fprintf(stderr, "unknown argument: %s\n", argv[i]);
            return 2;
        }
    }

    fnaf_host_init();
    fnaf_platform_seed_random(42u);

    if (script_path != NULL) {
        if (fnaf_host_load_script(script_path) != 0) {
            fprintf(stderr, "cannot read the script %s\n", script_path);
            return 1;
        }
        fnaf_host_set_input_script(g_script, g_script_length, 0);
    }

    if (ppm_path != NULL) {
        fnaf_host_open_ppm(ppm_path);
    }
    if (wav_path != NULL) {
        fnaf_host_open_wav(wav_path, 48000u);
    }

    fnaf_game_init_night(1);

    for (i = 0; i < frames; i++) {
        fnaf_game_step(1);
        fnaf_platform_present();
        if (ppm_path != NULL) {
            fnaf_host_write_ppm_frame();
        }
    }

    if (wav_path != NULL) {
        fnaf_host_close_wav();
    }
    fnaf_host_shutdown();
    return 0;
}
