/*
 * fnaf_mem.h - the single allocator layer.
 *
 * The whole game allocates through fnaf_alloc/fnaf_realloc/fnaf_free. There
 * is no malloc() anywhere else in the codebase, so the platform only has to
 * provide one primitive: a chunk of memory that can be handed back.
 *
 * The allocator is a simple first-fit free list over pages obtained from the
 * UEFI boot services. It is deliberately small and predictable: no size
 * classes, no thread safety (the game is single threaded), and every
 * allocation failure is reported to the caller instead of aborting.
 */
#ifndef FNAF_MEM_H
#define FNAF_MEM_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Allocate `bytes` bytes with `alignment` (must be a power of two).
 * Returns NULL if the request cannot be satisfied.
 */
void *fnaf_alloc(size_t bytes, size_t alignment);

/* Resize an existing block. The contents are preserved up to the smaller of
 * the old and new sizes. Returns NULL on failure, leaving the old block
 * untouched. */
void *fnaf_realloc(void *ptr, size_t old_bytes, size_t new_bytes, size_t alignment);

/* Release a block previously returned by fnaf_alloc/fnaf_realloc. */
void fnaf_free(void *ptr, size_t bytes);

/* Total bytes currently handed out, for the memory report. */
size_t fnaf_mem_used(void);

/* Peak number of bytes handed out since start, for the memory report. */
size_t fnaf_mem_peak(void);

#ifdef __cplusplus
}
#endif

#endif /* FNAF_MEM_H */
