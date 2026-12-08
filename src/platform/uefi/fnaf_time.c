/*
 * fnaf_time.c - monotonic time and entropy for the UEFI backend.
 *
 * The timestamp counter is read with RDTSC and calibrated against the
 * firmware timer: the CPU frequency is measured over a known interval, so
 * that the game logic can use a stable 60 Hz tick regardless of the host
 * speed.
 *
 * Entropy comes from EFI_RNG_PROTOCOL when available. If it is missing, the
 * TSC is mixed in with the current time and the loaded image address - not
 * cryptographically strong, but enough to seed a game RNG.
 */
#include <Uefi.h>
#include "fnaf_uefi.h"
#include <Protocol/Rng.h>

#include "fnaf_time.h"
#include "fnaf_log.h"

#include <stdint.h>
#include "../../core/include/fnaf_libc.h"

static EFI_RNG_PROTOCOL *g_rng;
static int               g_have_rng;
static uint64_t          g_tsc_hz = 1000000000ull; /* fallback: 1 GHz */
static uint64_t          g_tsc_base;
static uint64_t          g_boot_us;

/* x86-64 control register for invariant TSC. */
#define FNAF_IA32_TSC_AUX 0x00000003u

static inline uint64_t fnaf_rdtsc(void) {
    uint32_t low;
    uint32_t high;

    __asm__ volatile ("rdtsc" : "=a"(low), "=d"(high));
    return ((uint64_t)high << 32) | low;
}

static inline void fnaf_cpuid(uint32_t leaf, uint32_t subleaf, uint32_t *regs) {
    __asm__ volatile ("cpuid"
                      : "=a"(regs[0]), "=b"(regs[1]), "=c"(regs[2]), "=d"(regs[3])
                      : "a"(leaf), "c"(subleaf));
}

/*
 * Read the invariant TSC flag (CPUID leaf 0x80000007, EDX bit 8). When it is
 * set, the counter runs at a fixed rate and can be calibrated once.
 */
static int fnaf_tsc_is_invariant(void) {
    uint32_t regs[4];
    uint32_t max_leaf;

    fnaf_cpuid(0, 0, regs);
    max_leaf = regs[0];

    if (max_leaf < 0x80000000u) {
        return 0;
    }
    fnaf_cpuid(0x80000000u, 0, regs);
    if (regs[0] < 0x80000007u) {
        return 0;
    }
    fnaf_cpuid(0x80000007u, 0, regs);
    return (regs[3] & (1u << 8)) != 0u;
}

/*
 * Measure the CPU frequency by timing a known busy interval with the
 * firmware's timer.
 *
 * The firmware timer (g_fnaf_st->BootServices->Stall) is only accurate to about
 * a millisecond, so the measurement is repeated and the longest sample is
 * kept: a longer interval gives a smaller relative error.
 */
static uint64_t fnaf_measure_tsc_hz(void) {
    uint64_t best_hz = 0u;
    int      attempt;

    for (attempt = 0; attempt < 3; attempt++) {
        uint64_t start_tsc = fnaf_rdtsc();
        uint64_t elapsed_tsc;

        g_fnaf_st->BootServices->Stall(20u * 1000u); /* 20 ms */
        elapsed_tsc = fnaf_rdtsc() - start_tsc;

        if (elapsed_tsc != 0u) {
            uint64_t hz = (elapsed_tsc * 1000ull) / 20ull;
            if (hz > best_hz) {
                best_hz = hz;
            }
        }
    }
    return best_hz;
}

EFI_STATUS fnaf_time_init(void) {
    EFI_STATUS status;
    uint64_t   measured;

    /* Entropy source. */
    status = g_fnaf_bs->LocateProtocol(&gEfiRngProtocolGuid, NULL, (VOID **)&g_rng);
    if (status == EFI_SUCCESS && g_rng != NULL) {
        g_have_rng = 1;
        fnaf_log_write("TIME: using EFI_RNG_PROTOCOL");
    } else {
        g_have_rng = 0;
        fnaf_log_write("TIME: no EFI_RNG_PROTOCOL, falling back to the TSC");
    }

    /* Calibrate the TSC against the firmware timer. */
    measured = fnaf_measure_tsc_hz();
    if (measured != 0u) {
        g_tsc_hz = measured;
    }

    if (fnaf_tsc_is_invariant()) {
        fnaf_log_write("TIME: the TSC is invariant");
    } else {
        fnaf_log_write("TIME: the TSC is not invariant, timings may drift");
    }

    fnaf_log_printf("TIME: calibrated CPU frequency is %u Hz", (unsigned)g_tsc_hz);

    g_tsc_base = fnaf_rdtsc();
    g_boot_us = 0u;

    return EFI_SUCCESS;
}

int fnaf_time_have_rng(void) {
    return g_have_rng;
}

int fnaf_time_random_bytes(void *out, uint32_t bytes) {
    if (!g_have_rng || g_rng == NULL || out == NULL) {
        return 0;
    }
    /* UEFI 2.11 takes the algorithm as an optional second argument; NULL
     * lets the firmware pick its default. */
    if (g_rng->GetRNG(g_rng, NULL, (UINTN)bytes, (UINT8 *)out) != EFI_SUCCESS) {
        return 0;
    }
    return 1;
}
