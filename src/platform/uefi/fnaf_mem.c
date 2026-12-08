/*
 * fnaf_mem.c - the single allocator layer, UEFI implementation.
 *
 * Blocks are carved out of pages obtained from EFI_BOOT_SERVICES->
 * AllocatePages. A fixed-size header precedes every allocation so that
 * free() can find the owning arena and return the space to the free list.
 *
 * Layout invariants:
 *   - every block header is 64-byte aligned and every payload size is
 *     rounded up to a multiple of 64, so all blocks stay 64-byte aligned
 *     and adjacent blocks are exactly contiguous;
 *   - blocks in an arena are contiguous, which makes coalescing exact;
 *   - the allocator never aborts: a failed allocation returns NULL and the
 *     caller decides what to do (the spec requires an on-screen error
 *     rather than a crash).
 *
 * Arenas are not returned to the firmware during the run; the exit path
 * releases everything explicitly.
 */
#include <Uefi.h>
#include "fnaf_uefi.h"

#include "fnaf_mem.h"

#include <stdint.h>
#include "../../core/include/fnaf_libc.h"

#define FNAF_MEM_MAX_ALIGN 64u
#define FNAF_MEM_ARENA_MIN (64u * 1024u)
#define FNAF_MEM_MAGIC     0x464E41464D454D31ull /* "FNAFMEM1" */

typedef struct fnaf_block {
    struct fnaf_block *next;   /* next free block in the arena list */
    struct fnaf_block *prev;   /* previous free block, for coalescing */
    uint64_t           size;   /* usable payload size in bytes */
    uint64_t           arena;  /* arena base address */
    uint64_t           magic;
    uint64_t           pad[3]; /* pads the header to 64 bytes */
} fnaf_block;

typedef struct fnaf_arena {
    struct fnaf_arena *next;
    uint64_t           base;
    uint64_t           size;
    fnaf_block        *free_list;
    uint64_t           pad[4]; /* keeps the first block 64-byte aligned */
} fnaf_arena;

_Static_assert(sizeof(fnaf_block) % FNAF_MEM_MAX_ALIGN == 0, "block header must stay aligned");
_Static_assert(sizeof(fnaf_arena) % FNAF_MEM_MAX_ALIGN == 0, "arena header must stay aligned");

static fnaf_arena *g_arenas;
static size_t      g_used;
static size_t      g_peak;

static size_t fnaf_align_up(size_t v, size_t a) {
    return (v + (a - 1u)) & ~(a - 1u);
}

/* ------------------------------------------------------------------ */

static void fnaf_arena_insert_free(fnaf_arena *arena, fnaf_block *block) {
    fnaf_block *cur  = arena->free_list;
    fnaf_block *prev = NULL;

    /* Keep the free list sorted by address so that coalescing is exact. */
    while ((cur != NULL) && ((uintptr_t)cur < (uintptr_t)block)) {
        prev = cur;
        cur  = cur->next;
    }

    block->next = cur;
    block->prev = prev;
    if (prev != NULL) {
        prev->next = block;
    } else {
        arena->free_list = block;
    }
    if (cur != NULL) {
        cur->prev = block;
    }
    block->magic = FNAF_MEM_MAGIC;
}

static void fnaf_arena_remove_free(fnaf_arena *arena, fnaf_block *block) {
    if (block->prev != NULL) {
        block->prev->next = block->next;
    } else {
        arena->free_list = block->next;
    }
    if (block->next != NULL) {
        block->next->prev = block->prev;
    }
    block->next = NULL;
    block->prev = NULL;
}

/* Merge adjacent free blocks in the arena. */
static void fnaf_arena_coalesce(fnaf_arena *arena) {
    fnaf_block *cur = arena->free_list;

    while ((cur != NULL) && (cur->next != NULL)) {
        uintptr_t cur_end = (uintptr_t)cur + sizeof(fnaf_block) + cur->size;

        if (cur_end == (uintptr_t)cur->next) {
            fnaf_block *nxt = cur->next;
            cur->size = (size_t)((uintptr_t)nxt - (uintptr_t)cur) - sizeof(fnaf_block) + nxt->size;
            cur->next = nxt->next;
            if (cur->next != NULL) {
                cur->next->prev = cur;
            }
            continue;
        }
        cur = cur->next;
    }
}

/* ------------------------------------------------------------------ */

/*
 * Carve `bytes` out of the arena. The free block `cur` owns the byte range
 * [cur, cur + sizeof(fnaf_block) + cur->size), and its payload starts at
 * cur + sizeof(fnaf_block).
 */
static void *fnaf_alloc_from_arena(fnaf_arena *arena, size_t bytes) {
    fnaf_block *cur = arena->free_list;

    while (cur != NULL) {
        uintptr_t start = (uintptr_t)cur;
        uintptr_t limit = start + sizeof(fnaf_block) + cur->size;

        /* The payload must start at a 64-byte aligned address. */
        uintptr_t payload = start + sizeof(fnaf_block);

        if ((payload + bytes) <= limit) {
            fnaf_arena_remove_free(arena, cur);
            cur->size = bytes;
            cur->arena = arena->base;
            cur->magic = FNAF_MEM_MAGIC;

            /* Tail waste: the remainder becomes a free block if it fits. */
            {
                size_t rest = cur->size - bytes;

                if (rest > sizeof(fnaf_block)) {
                    fnaf_block *tail = (fnaf_block *)((uintptr_t)cur + sizeof(fnaf_block) + bytes);
                    tail->size = rest - sizeof(fnaf_block);
                    tail->arena = arena->base;
                    tail->next = NULL;
                    tail->prev = NULL;
                    tail->magic = FNAF_MEM_MAGIC;
                    cur->size = bytes;
                    fnaf_arena_insert_free(arena, tail);
                }
            }
            return (void *)payload;
        }
        cur = cur->next;
    }
    return NULL;
}

/* ------------------------------------------------------------------ */

static fnaf_arena *fnaf_arena_create(size_t wanted) {
    EFI_STATUS            status;
    EFI_PHYSICAL_ADDRESS  address = 0;
    uint64_t              pages;
    uint64_t              size;
    uint64_t              i;
    fnaf_arena           *arena;
    fnaf_block           *block;
    volatile uint8_t     *bytes;

    size = fnaf_align_up(wanted < FNAF_MEM_ARENA_MIN ? FNAF_MEM_ARENA_MIN : wanted, 4096u);
    pages = size / 4096u;

    status = g_fnaf_bs->AllocatePages(AllocateAnyPages, EfiLoaderData, pages, &address);
    if (status != EFI_SUCCESS) {
        /* Boot services may have a lower page limit; ask for less. */
        if (pages > 1u) {
            pages /= 2u;
            size = pages * 4096u;
            status = g_fnaf_bs->AllocatePages(AllocateAnyPages, EfiLoaderData, pages, &address);
        }
        if (status != EFI_SUCCESS) {
            return NULL;
        }
    }

    /* Zero the arena so that freed memory never leaks stale data. */
    bytes = (volatile uint8_t *)(uintptr_t)address;
    for (i = 0u; i < size; i++) {
        bytes[i] = 0u;
    }

    arena = (fnaf_arena *)(uintptr_t)address;
    arena->base = address;
    arena->size = size;
    arena->free_list = NULL;
    arena->next = g_arenas;
    g_arenas = arena;

    block = (fnaf_block *)((uintptr_t)address + sizeof(fnaf_arena));
    block->size = (size_t)(size - sizeof(fnaf_arena)) - sizeof(fnaf_block);
    block->arena = address;
    block->magic = FNAF_MEM_MAGIC;
    block->next = NULL;
    block->prev = NULL;
    fnaf_arena_insert_free(arena, block);

    return arena;
}

/* ------------------------------------------------------------------ */

void *fnaf_alloc(size_t bytes, size_t alignment) {
    fnaf_arena *arena;
    void       *result;

    if (bytes == 0u) {
        bytes = 1u;
    }
    if (alignment > FNAF_MEM_MAX_ALIGN) {
        alignment = FNAF_MEM_MAX_ALIGN;
    }

    /* Round the payload up so that the next block stays aligned. */
    bytes = fnaf_align_up(bytes, FNAF_MEM_MAX_ALIGN);

    for (arena = g_arenas; arena != NULL; arena = arena->next) {
        result = fnaf_alloc_from_arena(arena, bytes);
        if (result != NULL) {
            g_used += bytes;
            if (g_used > g_peak) {
                g_peak = g_used;
            }
            return result;
        }
    }

    /* No arena has room: grow by roughly the amount requested. */
    arena = fnaf_arena_create(bytes + 64u * 1024u);
    if (arena == NULL) {
        return NULL;
    }
    result = fnaf_alloc_from_arena(arena, bytes);
    if (result != NULL) {
        g_used += bytes;
        if (g_used > g_peak) {
            g_peak = g_used;
        }
    }
    return result;
}

void fnaf_free(void *ptr, size_t bytes) {
    fnaf_block *block;
    fnaf_arena *arena;

    (void)bytes;

    if (ptr == NULL) {
        return;
    }

    block = (fnaf_block *)((uintptr_t)ptr - sizeof(fnaf_block));
    if (block->magic != FNAF_MEM_MAGIC) {
        return; /* not ours; ignore rather than corrupt the heap */
    }

    arena = (fnaf_arena *)(uintptr_t)block->arena;
    if (arena == NULL) {
        return;
    }

    fnaf_arena_insert_free(arena, block);
    fnaf_arena_coalesce(arena);

    if (g_used >= block->size) {
        g_used -= block->size;
    } else {
        g_used = 0u;
    }
}

void *fnaf_realloc(void *ptr, size_t old_bytes, size_t new_bytes, size_t alignment) {
    void  *fresh;
    size_t copy;

    if (ptr == NULL) {
        return fnaf_alloc(new_bytes, alignment);
    }
    if (new_bytes == 0u) {
        fnaf_free(ptr, old_bytes);
        return NULL;
    }
    if (new_bytes <= old_bytes) {
        return ptr;
    }

    fresh = fnaf_alloc(new_bytes, alignment);
    if (fresh == NULL) {
        return NULL;
    }
    copy = old_bytes < new_bytes ? old_bytes : new_bytes;
    fnaf_memcpy(fresh, ptr, copy);
    fnaf_free(ptr, old_bytes);
    return fresh;
}

size_t fnaf_mem_used(void) {
    return g_used;
}

size_t fnaf_mem_peak(void) {
    return g_peak;
}
