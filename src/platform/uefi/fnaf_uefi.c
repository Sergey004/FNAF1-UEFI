/*
 * fnaf_uefi.c - the UEFI implementation of the platform boundary, and the
 * entry point of the game.
 *
 * This file implements everything declared in src/platform/platform.h for
 * the UEFI backend, plus EfiMain. It is the only place in the project that
 * talks to the firmware directly.
 */
#include <Uefi.h>
#include "fnaf_uefi.h"

#include "../platform.h"

#include "../../core/include/fnaf_libc.h"
#include "../../core/include/fnaf_pak.h"
#include "../../core/include/fnaf_shell.h"
#include "fnaf_file.h"
#include "fnaf_gop.h"
#include "fnaf_input.h"
#include "fnaf_libc.h"
#include "fnaf_log.h"
#include "fnaf_mem.h"
#include "fnaf_time.h"

#include <stdint.h>

#include <Protocol/PciIo.h>

#include "../../audio/include/fnaf_audio_uefi.h"
#include "../../audio/include/fnaf_mixer.h"

#include "../../render/include/fnaf_render.h"

/* ------------------------------------------------------------------ */
/* State                                                               */
/* ------------------------------------------------------------------ */

static EFI_SYSTEM_TABLE *g_st;
static uint8_t          *g_framebuffer;
static uint64_t          g_start_us;
static uint64_t          g_tsc_hz;
static uint64_t          g_tsc_base;

/* xorshift64* state, seeded from the entropy source. */
static uint64_t g_rng_state = 0x9E3779B97F4A7C15ull;

/* Audio state. */
static fnaf_mixer g_mixer;
static int16_t   *g_audio_block;
static uint32_t   g_audio_block_frames;
static int        g_audio_initialized;

/* ------------------------------------------------------------------ */
/* Time                                                                */
/* ------------------------------------------------------------------ */

static inline uint64_t fnaf_rdtsc(void) {
    uint32_t low;
    uint32_t high;

    __asm__ volatile ("rdtsc" : "=a"(low), "=d"(high));
    return ((uint64_t)high << 32) | low;
}

uint64_t fnaf_platform_tsc(void) {
    uint32_t low;
    uint32_t high;

    __asm__ volatile ("rdtsc" : "=a"(low), "=d"(high));
    return ((uint64_t)high << 32) | low;
}

uint64_t fnaf_platform_time_us(void) {
    uint64_t tsc = fnaf_rdtsc();

    return g_start_us + ((tsc - g_tsc_base) * 1000000ull) / g_tsc_hz;
}

uint64_t fnaf_platform_cpu_hz(void) {
    return g_tsc_hz;
}

uint64_t fnaf_platform_uptime_ms(void) {
    return fnaf_platform_time_us() / 1000ull;
}

void fnaf_platform_stall_us(uint64_t us) {
    uint64_t deadline = fnaf_platform_time_us() + us;

    while (fnaf_platform_time_us() < deadline) {
        __asm__ volatile ("pause");
    }
}

/* ------------------------------------------------------------------ */
/* Randomness                                                          */
/* ------------------------------------------------------------------ */

void fnaf_platform_seed_random(uint64_t seed) {
    if (seed == 0u) {
        seed = 0x9E3779B97F4A7C15ull;
    }
    g_rng_state = seed;
}

uint32_t fnaf_platform_random_u32(void) {
    /* xorshift64* */
    uint64_t x = g_rng_state;

    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    g_rng_state = x;

    return (uint32_t)((x * 0x2545F4914F6CDD1Dull) >> 32);
}

/* ------------------------------------------------------------------ */
/* Memory                                                              */
/* ------------------------------------------------------------------ */

void *fnaf_platform_alloc(size_t bytes) {
    return fnaf_alloc(bytes, 64u);
}

void fnaf_platform_free(void *ptr) {
    fnaf_free(ptr, 0u);
}

/* ------------------------------------------------------------------ */
/* Frame buffer                                                        */
/* ------------------------------------------------------------------ */

uint8_t *fnaf_platform_framebuffer(void) {
    return g_framebuffer;
}

void fnaf_platform_present(void) {
    uint64_t tsc_start = fnaf_platform_tsc();
    fnaf_gop_present(g_framebuffer, FNAF_FRAME_WIDTH, FNAF_FRAME_HEIGHT);
    fnaf_timing_record(FNAF_TIMING_PRESENT, fnaf_platform_tsc() - tsc_start);
}

/* ------------------------------------------------------------------ */
/* Input                                                               */
/* ------------------------------------------------------------------ */

int fnaf_platform_poll_input(fnaf_input_event *events, int max_events,
                              fnaf_mouse_state *mouse) {
    return fnaf_input_poll(events, max_events, mouse);
}

/* ------------------------------------------------------------------ */
/* Files                                                               */
/* ------------------------------------------------------------------ */

int fnaf_platform_file_open(const char *path) {
    return fnaf_file_open(path);
}

int64_t fnaf_platform_file_read(int handle, void *dst, size_t bytes, uint64_t offset) {
    return fnaf_file_read(handle, dst, bytes, offset);
}

int64_t fnaf_platform_file_write(int handle, const void *src, size_t bytes, uint64_t offset) {
    return fnaf_file_write(handle, src, bytes, offset);
}

void fnaf_platform_file_close(int handle) {
    fnaf_file_close(handle);
}

int fnaf_platform_file_writable(void) {
    return fnaf_file_writable();
}

/* ------------------------------------------------------------------ */
/* Audio                                                               */
/* ------------------------------------------------------------------ */

/*
 * The audio device is optional: EFI_AUDIO_IO_PROTOCOL comes from AudioDxe,
 * which is not part of the UEFI specification. Without it the game runs
 * silently and says so in the log.
 */
void fnaf_platform_audio_submit(const int16_t *samples, size_t frames) {
    fnaf_audio_uefi_submit(samples, frames);
}

uint32_t fnaf_platform_audio_sample_rate(void) {
    return fnaf_audio_uefi_sample_rate();
}

int fnaf_platform_audio_available(void) {
    return g_audio_initialized;
}

void fnaf_platform_audio_frame(void) {
    if (!g_audio_initialized || g_audio_block == NULL) {
        return;
    }
    fnaf_mixer_render(&g_mixer, g_audio_block, g_audio_block_frames);
    fnaf_audio_uefi_submit(g_audio_block, g_audio_block_frames);
}

/* ------------------------------------------------------------------ */
/* Diagnostics                                                         */
/* ------------------------------------------------------------------ */

void fnaf_platform_log(const char *msg) {
    fnaf_log_write(msg);
}

void fnaf_platform_fatal(const char *msg) {
    fnaf_log_write("FATAL:");
    fnaf_log_write(msg);

    /* Show the error on the screen as well, then stop. */
    if (g_st != NULL && g_st->ConOut != NULL) {
        CHAR16 wide[256];
        size_t  i = 0u;

        while ((msg[i] != '\0') && (i < sizeof(wide) - 2u)) {
            wide[i] = (CHAR16)(uint8_t)msg[i];
            i++;
        }
        wide[i++] = L'\r';
        wide[i++] = L'\n';
        wide[i] = L'\0';
        g_st->ConOut->OutputString(g_st->ConOut, wide);
    }

    /* Give the user a moment to read the message, then halt the CPU. */
    fnaf_platform_stall_us(2000000ull);
    for (;;) {
        __asm__ volatile ("hlt");
    }
}

/* Connect the HDA PCI controller to the AudioDxe driver so that
 * EFI_AUDIO_IO_PROTOCOL becomes available. Called after AudioDxe is
 * loaded via LoadImage/StartImage from the ESP. */
static void audio_connect_hda(EFI_HANDLE audio_dxe) {
    EFI_HANDLE drivers[2] = { audio_dxe, NULL };
    EFI_HANDLE *handles = NULL;
    UINTN count = 0;
    EFI_GUID pci_guid = gEfiPciIoProtocolGuid;

    if (g_fnaf_bs->LocateHandleBuffer(ByProtocol, &pci_guid, NULL,
                                      &count, &handles) != EFI_SUCCESS)
        return;

    for (UINTN i = 0; i < count; i++) {
        EFI_PCI_IO_PROTOCOL *pci = NULL;
        uint32_t cls = 0;

        if (g_fnaf_bs->HandleProtocol(handles[i], &pci_guid, (void **)&pci) != EFI_SUCCESS)
            continue;
        /* Class code at offset 0x08: [31:24] base class, [23:16] sub-class */
        if (pci->Pci.Read(pci, EfiPciIoWidthUint32, 0x08, 1, &cls) != EFI_SUCCESS)
            continue;
        if ((cls >> 16) != 0x0403)          /* multimedia / HD Audio */
            continue;

        if (g_fnaf_bs->ConnectController(handles[i], drivers, NULL, TRUE) != EFI_SUCCESS)
            fnaf_log_write("AUDIO: ConnectController on HDA failed");
    }
    g_fnaf_bs->FreePool(handles);
}

/* ------------------------------------------------------------------ */
/* Entry point                                                         */
/* ------------------------------------------------------------------ */

EFI_STATUS EFIAPI EfiMain(EFI_HANDLE ImageHandle, EFI_SYSTEM_TABLE *SystemTable) {
    EFI_STATUS status;
    uint64_t   seed = 0u;

    g_st = SystemTable;

    /* The freestanding build has no EDK2 C runtime, so the UEFI globals
     * are filled in here. */
    g_fnaf_st = SystemTable;
    g_fnaf_bs = SystemTable->BootServices;
    g_fnaf_image_handle = ImageHandle;

    /* The watchdog would reboot the machine after about five minutes. */
    g_fnaf_bs->SetWatchdogTimer(0, 0, 0, NULL);

    fnaf_log_init();
    fnaf_log_write("FNAF-UEFI: starting up");

    /* Time. */
    status = fnaf_time_init();
    if (status != EFI_SUCCESS) {
        fnaf_log_write("TIME: initialisation failed");
    }
    g_tsc_hz = fnaf_platform_cpu_hz();
    if (g_tsc_hz == 0u) {
        g_tsc_hz = 1000000000ull;
    }
    g_tsc_base = fnaf_rdtsc();
    g_start_us = 0u;

    /* Entropy. */
    if (!fnaf_time_random_bytes(&seed, (uint32_t)sizeof(seed))) {
        seed = 0u;
    }
    if (seed == 0u) {
        seed = fnaf_rdtsc() ^ (uint64_t)(uintptr_t)ImageHandle ^ g_start_us;
    }
    fnaf_platform_seed_random(seed);
    fnaf_log_printf("BOOT: entropy seed is %08x", (unsigned)seed);

    /* Files. */
    status = fnaf_file_init();
    if (status != EFI_SUCCESS) {
        fnaf_log_write("FS: no FAT volume, the game cannot load its data");
    }

    /* Load AudioDxe from the ESP (next to BOOTX64.EFI). The UEFI spec does not
     * include EFI_AUDIO_IO_PROTOCOL; it is provided by AudioDxe from OpenCore.
     * Read the entire file into memory, then load it via LoadImage with a
     * memory buffer (avoids device path construction complexity). */
    {
        int handle = fnaf_platform_file_open("\\EFI\\BOOT\\AudioDxe.efi");
        if (handle >= 0) {
            uint8_t *dxe_data = NULL;
            uint32_t dxe_size = 0;
            EFI_HANDLE audio_dxe_handle = NULL;

            dxe_data = (uint8_t *)fnaf_alloc(1024 * 1024, 64u);
            if (dxe_data != NULL) {
                dxe_size = (uint32_t)fnaf_platform_file_read(handle,
                    dxe_data, 1024 * 1024, 0);
                if (dxe_size > 0) {
                    status = g_fnaf_bs->LoadImage(FALSE, g_fnaf_image_handle,
                        NULL, dxe_data, dxe_size, &audio_dxe_handle);
                    if (status == EFI_SUCCESS) {
                        status = g_fnaf_bs->StartImage(audio_dxe_handle, NULL, NULL);
                        if (status != EFI_SUCCESS) {
                            fnaf_log_write("AUDIO: AudioDxe loaded but StartImage failed");
                        } else {
                            audio_connect_hda(audio_dxe_handle);
                        }
                    } else {
                        fnaf_log_write("AUDIO: AudioDxe LoadImage failed");
                    }
                }
                fnaf_platform_free(dxe_data);
            }
            fnaf_platform_file_close(handle);
        } else {
            fnaf_log_write("AUDIO: AudioDxe.efi not found on ESP");
        }
    }

    /* Audio. */
    status = fnaf_audio_uefi_init();
    if (status != EFI_SUCCESS) {
        fnaf_log_write("AUDIO: no audio device, the game runs silently");
    } else {
        fnaf_log_write("AUDIO: audio device found");
        fnaf_mixer_init(&g_mixer, fnaf_audio_uefi_sample_rate());
        g_audio_block_frames = 480u; /* 10 ms at 48 kHz */
        g_audio_block = (int16_t *)fnaf_alloc((size_t)g_audio_block_frames * 4u, 16u);
        if (g_audio_block == NULL) {
            fnaf_log_write("AUDIO: not enough memory for the audio buffer");
        }
    }

    /* Graphics. */
    status = fnaf_gop_init();
    if (status != EFI_SUCCESS) {
        fnaf_platform_fatal("No usable graphics output protocol was found.");
        return status;
    }

    /* The internal frame buffer. */
    g_framebuffer = (uint8_t *)fnaf_alloc((size_t)FNAF_FRAME_WIDTH * FNAF_FRAME_HEIGHT * 4u, 64u);
    if (g_framebuffer == NULL) {
        fnaf_platform_fatal("Not enough memory for the frame buffer.");
        return EFI_OUT_OF_RESOURCES;
    }
    fnaf_memset(g_framebuffer, 0, (size_t)FNAF_FRAME_WIDTH * FNAF_FRAME_HEIGHT * 4u);

    /* Input. */
    status = fnaf_input_init();
    if (status != EFI_SUCCESS) {
        fnaf_log_write("INPUT: no keyboard, the game cannot be controlled");
    }
    fnaf_log_printf("INPUT: %s", fnaf_input_description());

    fnaf_log_write("BOOT: platform ready");
    fnaf_log_flush();

    /* The data. The pak sits next to the boot image. */
    {
        fnaf_pak  pak;
        fnaf_game game;
        fnaf_shell shell;

        if (fnaf_pak_open(&pak, "fnaf1.pak") != 0) {
            fnaf_platform_fatal("The game data (fnaf1.pak) could not be opened.");
            fnaf_gop_shutdown();
            return EFI_NOT_FOUND;
        }
        fnaf_log_printf("BOOT: the pak holds %u textures and %u sounds",
                        (unsigned)pak.texture_count, (unsigned)pak.sound_count);

        fnaf_shell_init(&shell);
        fnaf_memset(&game, 0, sizeof(game));
        fnaf_shell_run(&shell, &game, &pak);

        fnaf_pak_close(&pak);
    }

    fnaf_log_write("BOOT: game finished, shutting down");
    fnaf_gop_shutdown();
    fnaf_audio_uefi_shutdown();

    return EFI_SUCCESS;
}
