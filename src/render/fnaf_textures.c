/*
 * fnaf_textures.c - the texture cache.
 */
#include "include/fnaf_textures.h"

#include "../platform/platform.h"

#include <stddef.h>
#include <stdint.h>
#include "../core/include/fnaf_libc.h"
#include "include/fnaf_render.h"

int fnaf_textures_init(fnaf_texture_cache *cache, fnaf_pak *pak) {
    fnaf_memset(cache, 0, sizeof(*cache));
    cache->pak = pak;
    return (pak != NULL) ? 0 : -1;
}

void fnaf_textures_shutdown(fnaf_texture_cache *cache) {
    uint32_t i;

    for (i = 0u; i < FNAF_TEXTURE_CACHE_SIZE; i++) {
        if (cache->slots[i].valid && (cache->slots[i].image.pixels != NULL)) {
            fnaf_platform_free(cache->slots[i].image.pixels);
        }
        cache->slots[i].image.pixels = NULL;
        cache->slots[i].valid = 0;
        cache->slots[i].pinned = 0;
    }
    cache->pak = NULL;
}

/* Pin a texture so it is never evicted from the cache. Returns 0 on success. */
int fnaf_textures_pin(fnaf_texture_cache *cache, const char *name) {
    uint32_t i;

    if ((cache == NULL) || (cache->pak == NULL) || (name == NULL)) {
        return -1;
    }

    for (i = 0u; i < FNAF_TEXTURE_CACHE_SIZE; i++) {
        if (cache->slots[i].valid && (cache->slots[i].entry != NULL) &&
            (fnaf_strcmp(cache->slots[i].entry->name, name) == 0)) {
            cache->slots[i].pinned = 1;
            return 0;
        }
    }
    return -1;
}

/*
 * Find a texture and decode it if it is not in the cache yet.
 *
 * Returns NULL if the texture does not exist or cannot be decoded. The
 * returned image stays valid until the cache is full and the slot is
 * reused.
 */
const fnaf_image *fnaf_textures_get(fnaf_texture_cache *cache, const char *name) {
    const fnaf_pak_texture *entry;
    fnaf_texture_slot *slot;
    uint8_t *pixels;
    uint32_t i;

    if ((cache == NULL) || (cache->pak == NULL) || (name == NULL)) {
        return NULL;
    }

    /* Is it already decoded? */
    for (i = 0u; i < FNAF_TEXTURE_CACHE_SIZE; i++) {
        if (cache->slots[i].valid && (cache->slots[i].entry != NULL) &&
            (fnaf_strcmp(cache->slots[i].entry->name, name) == 0)) {
            return &cache->slots[i].image;
        }
    }

    entry = fnaf_pak_find_texture(cache->pak, name);
    if (entry == NULL) {
        return NULL;
    }

    /* Count decoder calls (should be zero per frame after warmup). */
    fnaf_timing_decoder_calls_inc();

    /* Take a slot: prefer an empty one, then the oldest unpinned one. */
    slot = NULL;
    for (i = 0u; i < FNAF_TEXTURE_CACHE_SIZE; i++) {
        if (!cache->slots[i].valid) {
            slot = &cache->slots[i];
            break;
        }
        if (!cache->slots[i].pinned) {
            slot = &cache->slots[i];
        }
    }
    if (slot == NULL) {
        /* All slots are pinned; can't cache this texture. Just decode it
         * without caching. */
        pixels = (uint8_t *)fnaf_platform_alloc(fnaf_pak_texture_bytes(entry));
        if (pixels == NULL) {
            return NULL;
        }
        if (fnaf_pak_decode_texture(cache->pak, entry, pixels) != 0) {
            fnaf_platform_free(pixels);
            return NULL;
        }
        return NULL;
    }

    if (slot->valid && (slot->image.pixels != NULL)) {
        fnaf_platform_free(slot->image.pixels);
        slot->image.pixels = NULL;
        slot->valid = 0;
    }

    pixels = (uint8_t *)fnaf_platform_alloc(fnaf_pak_texture_bytes(entry));
    if (pixels == NULL) {
        return NULL;
    }

    if (fnaf_pak_decode_texture(cache->pak, entry, pixels) != 0) {
        fnaf_platform_free(pixels);
        return NULL;
    }

    slot->entry = entry;
    slot->image.width = entry->width;
    slot->image.height = entry->height;
    slot->image.stride = entry->width * 4u;
    slot->image.pixels = pixels;
    /*
     * A DXT1 texture has no alpha channel, so it is fully opaque and the
     * blitter can copy its rows instead of blending them.
     */
    slot->image.opaque = (entry->format == FNAF_TEXFMT_DXT1) ||
                         (entry->format == FNAF_TEXFMT_A8R8G8B8);
    slot->valid = 1;

    return &slot->image;
}
