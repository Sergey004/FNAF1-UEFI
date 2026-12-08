/*
 * fnaf_platform.h - the one and only boundary between the portable game code
 * and the host environment.
 *
 * Everything in src/core, src/render, src/gfx and src/audio depends on this
 * header and nothing else. There are no #ifdefs and no function pointers
 * hidden in the portable code: the implementation is selected at link time
 * (src/platform/uefi for the EFI build, src/platform/host for tests).
 *
 * All types are fixed-width (stdint.h) so that the same header compiles for
 * x86-64 UEFI and for the 64-bit host test build without any conversion.
 */
#ifndef FNAF_PLATFORM_H
#define FNAF_PLATFORM_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------ */
/* Fixed sizes shared by the renderer, the mixer and the pak loader.   */
/* ------------------------------------------------------------------ */

#define FNAF_FRAME_WIDTH  1280
#define FNAF_FRAME_HEIGHT 720

/* ------------------------------------------------------------------ */
/* Memory                                                              */
/* ------------------------------------------------------------------ */

/*
 * The single allocator layer. All dynamic memory in the game goes through
 * these two calls; there is no malloc() anywhere else in the codebase.
 * fnaf_platform_alloc returns NULL on failure - callers must check.
 */
void *fnaf_platform_alloc(size_t bytes);
void  fnaf_platform_free(void *ptr);

/* ------------------------------------------------------------------ */
/* Frame buffer                                                        */
/* ------------------------------------------------------------------ */

/*
 * The frame buffer is BGRA8, FNAF_FRAME_WIDTH x FNAF_FRAME_HEIGHT, owned by
 * the platform layer. The renderer writes into it; present() pushes it to the
 * screen. The pointer is valid for the whole lifetime of the program.
 */
uint8_t *fnaf_platform_framebuffer(void);

/*
 * Push the current contents of the frame buffer to the screen. On UEFI this
 * blits (with nearest-neighbour scaling if the display mode differs); on the
 * host backend it may be a no-op.
 */
void fnaf_platform_present(void);

/* ------------------------------------------------------------------ */
/* Time                                                                */
/* ------------------------------------------------------------------ */

/* Monotonic microseconds. Never goes backwards. */
uint64_t fnaf_platform_time_us(void);

/* High-resolution counter for frame-stage measurements (TSC on x86-64).
 * Only used for relative timing within a single run. */
uint64_t fnaf_platform_tsc(void);

/* CPU frequency in Hz, used to calibrate the TSC on UEFI. */
uint64_t fnaf_platform_cpu_hz(void);

/* Busy-wait for the given number of microseconds. */
void fnaf_platform_stall_us(uint64_t us);

/* ------------------------------------------------------------------ */
/* Randomness                                                          */
/* ------------------------------------------------------------------ */

/*
 * Seed the platform entropy source. The UEFI backend uses EFI_RNG_PROTOCOL
 * when present and falls back to the TSC otherwise.
 */
void fnaf_platform_seed_random(uint64_t seed);

/* Uniform 32-bit random value. */
uint32_t fnaf_platform_random_u32(void);

/* ------------------------------------------------------------------ */
/* Input                                                               */
/* ------------------------------------------------------------------ */

/* Logical keys, mapped from the platform's native codes. */
typedef enum {
    FNAF_KEY_NONE = 0,
    FNAF_KEY_UP,
    FNAF_KEY_DOWN,
    FNAF_KEY_LEFT,
    FNAF_KEY_RIGHT,
    FNAF_KEY_ENTER,
    FNAF_KEY_ESCAPE,
    FNAF_KEY_SPACE,
    FNAF_KEY_Q,
    FNAF_KEY_E,
    FNAF_KEY_Z,
    FNAF_KEY_C,
    FNAF_KEY_COUNT
} fnaf_key;

/*
 * One input sample. The game reads a whole frame's worth of events at once
 * so that the simulation sees exactly the same event order as the reference.
 */
typedef struct {
    fnaf_key key;
    int      pressed;   /* 1 = pressed this frame, 0 = released */
} fnaf_input_event;

/* Mouse buttons. */
#define FNAF_MOUSE_LEFT   0x01
#define FNAF_MOUSE_RIGHT  0x02
#define FNAF_MOUSE_MIDDLE 0x04

/*
 * Mouse state, in framebuffer pixels.
 *
 * The original PC game is played with the mouse almost exclusively: the
 * cursor's horizontal position turns the office view, and the doors, the
 * lights and the camera buttons are clicked. The state therefore carries
 * the position, the buttons that are held down and the buttons that were
 * pressed or released this frame, so that the game can work with edges.
 */
typedef struct {
    int      present;    /* 1 if a pointing device was found at all */
    int      x;
    int      y;
    int      dx;         /* movement since the last frame */
    int      dy;
    int      buttons;    /* the buttons that are held down now */
    int      pressed;    /* the buttons that went down this frame */
    int      released;   /* the buttons that came up this frame */
} fnaf_mouse_state;

/*
 * Collect pending input. Returns the number of events written to `events`
 * (at most `max_events`), and fills in `mouse`.
 */
int fnaf_platform_poll_input(fnaf_input_event *events, int max_events,
                              fnaf_mouse_state *mouse);

/* ------------------------------------------------------------------ */
/* Files                                                               */
/* ------------------------------------------------------------------ */

/*
 * Open a file relative to the directory that holds the boot image (UEFI) or
 * relative to the current directory (host). Paths use backslashes, as the
 * UEFI filesystem protocol requires.
 *
 * Returns a handle >= 0 on success, -1 if the file does not exist.
 */
int fnaf_platform_file_open(const char *path);

/* Read up to `bytes` at `offset`. Returns the number of bytes read. */
int64_t fnaf_platform_file_read(int handle, void *dst, size_t bytes, uint64_t offset);

/* Write `bytes` at `offset`. Returns the number of bytes written. */
int64_t fnaf_platform_file_write(int handle, const void *src, size_t bytes, uint64_t offset);

void fnaf_platform_file_close(int handle);

/* 1 if the file exists and can be opened for writing. */
int fnaf_platform_file_writable(void);

/* ------------------------------------------------------------------ */
/* Audio                                                               */
/* ------------------------------------------------------------------ */

/*
 * Submit a block of PCM (signed 16-bit, stereo, interleaved) to the audio
 * device. On a backend without an audio device this is a no-op.
 */
void fnaf_platform_audio_submit(const int16_t *samples, size_t frames);

/* Submit one frame of mixed audio to the device. The platform layer owns
 * the mixer state and the output buffer; the portable code just calls
 * this once per frame. Returns 1 if audio is available. */
void fnaf_platform_audio_frame(void);

/* Device sample rate, or 0 if there is no audio device. */
uint32_t fnaf_platform_audio_sample_rate(void);

/* 1 if an audio device is present. */
int fnaf_platform_audio_available(void);

/* ------------------------------------------------------------------ */
/* Diagnostics                                                         */
/* ------------------------------------------------------------------ */

/* Write a line to the diagnostic log. */
void fnaf_platform_log(const char *msg);

/* Write a line to the log and to the screen, then halt. */
void fnaf_platform_fatal(const char *msg);

/* Number of milliseconds since start, for the frame timing statistics. */
uint64_t fnaf_platform_uptime_ms(void);

#ifdef __cplusplus
}
#endif

#endif /* FNAF_PLATFORM_H */
