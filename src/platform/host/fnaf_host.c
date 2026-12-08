/*
 * fnaf_host.c - the host implementation of the platform boundary.
 *
 * The host backend is what the tests use: it renders frames into PPM files,
 * writes audio into WAV files and replays a scripted input sequence. No
 * window is opened, so the whole game can be exercised headlessly.
 */
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../platform.h"

#include "fnaf_host.h"

static uint8_t *g_framebuffer;
static uint64_t g_start_us;
static uint64_t g_rng_state = 0x9E3779B97F4A7C15ull;
static uint64_t g_frame_counter;

/* Monotonic wall-clock time in microseconds. clock() measures processor
 * time, which is not what the game loop needs. */
uint64_t fnaf_platform_tsc(void) {
    uint32_t low;
    uint32_t high;

    __asm__ volatile ("rdtsc" : "=a"(low), "=d"(high));
    return ((uint64_t)high << 32) | low;
}

static uint64_t fnaf_host_now_us(void) {
    struct timespec ts;

    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) {
        return 0u;
    }
    return (uint64_t)ts.tv_sec * 1000000ull + (uint64_t)(ts.tv_nsec / 1000);
}

/* Scripted input. */
static fnaf_host_input_script *g_script;
static uint32_t                g_script_length;
static uint32_t                g_script_position;
static int                     g_script_repeat;

/* Scripted mouse. */
static fnaf_host_mouse_script *g_mouse_script;
static uint32_t               g_mouse_script_length;
static uint32_t               g_mouse_script_position;
static int                    g_mouse_script_repeat;
static int                    g_mouse_x = 640;
static int                    g_mouse_y = 360;
static int                    g_mouse_buttons;

/* Frame output. */
static FILE *g_ppm;
static uint32_t g_ppm_frame;

/* Audio output. */
static FILE *g_wav;
static uint32_t g_wav_frames;

/* ------------------------------------------------------------------ */

void fnaf_host_init(void) {
    g_framebuffer = (uint8_t *)calloc((size_t)FNAF_FRAME_WIDTH * FNAF_FRAME_HEIGHT * 4u, 1u);
    g_start_us = fnaf_host_now_us();
}

void fnaf_host_shutdown(void) {
    free(g_framebuffer);
    g_framebuffer = NULL;

    if (g_ppm != NULL) {
        fclose(g_ppm);
        g_ppm = NULL;
    }
    if (g_wav != NULL) {
        fclose(g_wav);
        g_wav = NULL;
    }
}

/* ------------------------------------------------------------------ */

void fnaf_host_set_input_script(fnaf_host_input_script *script, uint32_t length, int repeat) {
    g_script = script;
    g_script_length = length;
    g_script_position = 0u;
    g_script_repeat = repeat;
}

void fnaf_host_set_mouse_script(fnaf_host_mouse_script *script, uint32_t length, int repeat) {
    g_mouse_script = script;
    g_mouse_script_length = length;
    g_mouse_script_position = 0u;
    g_mouse_script_repeat = repeat;
}

/*
 * Open a PPM writer. PPM is the simplest possible frame format: a P6
 * header followed by the raw RGB pixels.
 */
int fnaf_host_open_ppm(const char *path) {
    g_ppm = fopen(path, "wb");
    if (g_ppm == NULL) {
        return -1;
    }
    g_ppm_frame = 0u;
    return 0;
}

/* Write the current frame buffer as a PPM image. */
int fnaf_host_write_ppm_frame(void) {
    uint32_t x;
    uint32_t y;
    uint8_t *row;

    if (g_ppm == NULL) {
        return -1;
    }

    fprintf(g_ppm, "P6\n%u %u\n255\n", (unsigned)FNAF_FRAME_WIDTH, (unsigned)FNAF_FRAME_HEIGHT);

    row = (uint8_t *)malloc((size_t)FNAF_FRAME_WIDTH * 3u);
    if (row == NULL) {
        return -1;
    }

    for (y = 0u; y < FNAF_FRAME_HEIGHT; y++) {
        const uint8_t *src = g_framebuffer + (size_t)y * FNAF_FRAME_WIDTH * 4u;

        for (x = 0u; x < FNAF_FRAME_WIDTH; x++) {
            row[x * 3u + 0u] = src[x * 4u + 2u]; /* R */
            row[x * 3u + 1u] = src[x * 4u + 1u]; /* G */
            row[x * 3u + 2u] = src[x * 4u + 0u]; /* B */
        }
        fwrite(row, 1u, (size_t)FNAF_FRAME_WIDTH * 3u, g_ppm);
    }

    free(row);
    g_ppm_frame++;
    return 0;
}

uint32_t fnaf_host_ppm_frames(void) {
    return g_ppm_frame;
}

/* ------------------------------------------------------------------ */

int fnaf_host_open_wav(const char *path, uint32_t sample_rate) {
    g_wav = fopen(path, "wb");
    if (g_wav == NULL) {
        return -1;
    }
    g_wav_frames = 0u;

    /* A minimal RIFF/WAVE header; the sizes are patched on close. */
    fwrite("RIFF", 1u, 4u, g_wav);
    fwrite("\0\0\0\0", 1u, 4u, g_wav);
    fwrite("WAVE", 1u, 4u, g_wav);
    fwrite("fmt ", 1u, 4u, g_wav);
    fwrite("\x10\0\0\0", 1u, 4u, g_wav);
    fwrite("\x01\0", 1u, 2u, g_wav);       /* PCM */
    fwrite("\x02\0", 1u, 2u, g_wav);       /* stereo */
    fwrite("\x40\x1f\0\0", 1u, 4u, g_wav); /* sample rate */
    fwrite("\x80\x3e\0\0", 1u, 4u, g_wav); /* byte rate */
    fwrite("\x04\0", 1u, 2u, g_wav);       /* block align */
    fwrite("\x10\0", 1u, 2u, g_wav);       /* bits per sample */
    fwrite("data", 1u, 4u, g_wav);
    fwrite("\0\0\0\0", 1u, 4u, g_wav);
    return 0;
}

void fnaf_host_close_wav(void) {
    uint32_t data_size;
    uint32_t riff_size;

    if (g_wav == NULL) {
        return;
    }

    data_size = g_wav_frames * 4u;
    riff_size = 36u + data_size;

    fseek(g_wav, 4, SEEK_SET);
    fwrite(&riff_size, 1u, 4u, g_wav);
    fseek(g_wav, 40, SEEK_SET);
    fwrite(&data_size, 1u, 4u, g_wav);
    fclose(g_wav);
    g_wav = NULL;
}

/* ------------------------------------------------------------------ */
/* Platform implementation                                             */
/* ------------------------------------------------------------------ */

void *fnaf_platform_alloc(size_t bytes) {
    return calloc(1u, bytes);
}

void fnaf_platform_free(void *ptr) {
    free(ptr);
}

uint8_t *fnaf_platform_framebuffer(void) {
    return g_framebuffer;
}

void fnaf_platform_present(void) {
    g_frame_counter++;
}

uint64_t fnaf_platform_time_us(void) {
    return fnaf_host_now_us() - g_start_us;
}

uint64_t fnaf_platform_cpu_hz(void) {
    return 1000000000ull;
}

void fnaf_platform_stall_us(uint64_t us) {
    (void)us;
}

uint64_t fnaf_platform_uptime_ms(void) {
    return fnaf_platform_time_us() / 1000ull;
}

void fnaf_platform_seed_random(uint64_t seed) {
    if (seed == 0u) {
        seed = 0x9E3779B97F4A7C15ull;
    }
    g_rng_state = seed;
}

uint32_t fnaf_platform_random_u32(void) {
    uint64_t x = g_rng_state;

    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    g_rng_state = x;

    return (uint32_t)((x * 0x2545F4914F6CDD1Dull) >> 32);
}

int fnaf_platform_poll_input(fnaf_input_event *events, int max_events,
                              fnaf_mouse_state *mouse) {
    int count = 0;

    if (mouse != NULL) {
        int previous_x = g_mouse_x;
        int previous_y = g_mouse_y;
        int previous_buttons = g_mouse_buttons;

        memset(mouse, 0, sizeof(*mouse));
        mouse->present = (g_mouse_script != NULL) || (g_mouse_x != 0) || (g_mouse_y != 0);
        mouse->x = g_mouse_x;
        mouse->y = g_mouse_y;

        /* The scripted mouse steps. */
        if (g_mouse_script != NULL) {
            while (g_mouse_script_position < g_mouse_script_length) {
                const fnaf_host_mouse_script *step = &g_mouse_script[g_mouse_script_position];

                if (step->frame > g_frame_counter) {
                    break;
                }
                g_mouse_x = step->x;
                g_mouse_y = step->y;
                g_mouse_buttons = step->buttons;
                g_mouse_script_position++;

                if (g_mouse_script_position >= g_mouse_script_length) {
                    if (!g_mouse_script_repeat) {
                        break;
                    }
                    g_mouse_script_position = 0u;
                }
            }
            mouse->x = g_mouse_x;
            mouse->y = g_mouse_y;
        }

        mouse->buttons = g_mouse_buttons;
        mouse->dx = mouse->x - previous_x;
        mouse->dy = mouse->y - previous_y;
        mouse->pressed = mouse->buttons & ~previous_buttons;
        mouse->released = previous_buttons & ~mouse->buttons;
    }

    if (g_script == NULL || g_script_length == 0u) {
        return 0;
    }

    while ((g_script_position < g_script_length) && (count < max_events)) {
        const fnaf_host_input_script *step = &g_script[g_script_position];

        if (step->frame > g_frame_counter) {
            break;
        }
        events[count].key = step->key;
        events[count].pressed = step->pressed;
        count++;
        g_script_position++;

        if (g_script_position >= g_script_length) {
            if (!g_script_repeat) {
                break;
            }
            g_script_position = 0u;
        }
    }

    return count;
}

/*
 * The open files, so that the handle stays a small number: a pointer does
 * not fit into an int on a 64-bit host.
 */
#define FNAF_HOST_MAX_FILES 16
static FILE *g_files[FNAF_HOST_MAX_FILES];

int fnaf_platform_file_open(const char *path) {
    FILE *file = fopen(path, "rb");
    int   i;

    if (file == NULL) {
        return -1;
    }
    for (i = 0; i < FNAF_HOST_MAX_FILES; i++) {
        if (g_files[i] == NULL) {
            g_files[i] = file;
            return i;
        }
    }
    fclose(file);
    return -1;
}

int64_t fnaf_platform_file_read(int handle, void *dst, size_t bytes, uint64_t offset) {
    FILE   *file;
    size_t  read_bytes;

    if ((handle < 0) || (handle >= FNAF_HOST_MAX_FILES)) {
        return -1;
    }
    file = g_files[handle];

    if (file == NULL) {
        return -1;
    }
    if (fseek(file, (long)offset, SEEK_SET) != 0) {
        return -1;
    }
    read_bytes = fread(dst, 1u, bytes, file);
    return (int64_t)read_bytes;
}

int64_t fnaf_platform_file_write(int handle, const void *src, size_t bytes, uint64_t offset) {
    FILE   *file;
    size_t  written;

    if ((handle < 0) || (handle >= FNAF_HOST_MAX_FILES)) {
        return -1;
    }
    file = g_files[handle];

    if (file == NULL) {
        return -1;
    }
    if (fseek(file, (long)offset, SEEK_SET) != 0) {
        return -1;
    }
    written = fwrite(src, 1u, bytes, file);
    return (int64_t)written;
}

void fnaf_platform_file_close(int handle) {
    if ((handle < 0) || (handle >= FNAF_HOST_MAX_FILES)) {
        return;
    }
    if (g_files[handle] != NULL) {
        fclose(g_files[handle]);
        g_files[handle] = NULL;
    }
}

int fnaf_platform_file_writable(void) {
    return 1;
}

void fnaf_platform_audio_submit(const int16_t *samples, size_t frames) {
    if (g_wav != NULL && samples != NULL && frames > 0u) {
        fwrite(samples, 1u, frames * 4u, g_wav);
        g_wav_frames += (uint32_t)frames;
    }
}

uint32_t fnaf_platform_audio_sample_rate(void) {
    return g_wav != NULL ? 48000u : 0u;
}

int fnaf_platform_audio_available(void) {
    return g_wav != NULL;
}

void fnaf_platform_audio_frame(void) {
    /* Host backend: audio is written to WAV via fnaf_platform_audio_submit(),
     * called directly from the game loop. No per-frame action needed here.
     */
}

void fnaf_platform_log(const char *msg) {
    fprintf(stderr, "[log] %s\n", msg);
}

void fnaf_platform_fatal(const char *msg) {
    fprintf(stderr, "[fatal] %s\n", msg);
    exit(1);
}
