/*
 * fnaf_time.h - monotonic time and entropy for the UEFI backend.
 *
 * Time comes from the CPU timestamp counter, calibrated against the
 * firmware's own timer at startup. Entropy comes from EFI_RNG_PROTOCOL when
 * the firmware provides it, and from the TSC otherwise.
 */
#ifndef FNAF_TIME_H
#define FNAF_TIME_H

#include <Uefi.h>

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Calibrate the TSC and seed the entropy source. */
EFI_STATUS fnaf_time_init(void);

/* 1 if EFI_RNG_PROTOCOL was found and is being used. */
int fnaf_time_have_rng(void);

/*
 * Draw a random value from the firmware entropy source. Returns 0 and
 * leaves `out` untouched if no entropy source is available.
 */
int fnaf_time_random_bytes(void *out, uint32_t bytes);

#ifdef __cplusplus
}
#endif

#endif /* FNAF_TIME_H */
