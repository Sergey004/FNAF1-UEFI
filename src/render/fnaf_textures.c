/*
 * fnaf_textures.c - the texture cache.
 */
#include "include/fnaf_textures.h"

#include "../platform/platform.h"

#include <stddef.h>
#include <stdint.h>
#include "../core/include/fnaf_libc.h"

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
    }
    cache->pak = NULL;
}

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

    /* Take a slot, reusing the oldest one. */
    slot = &cache->slots[cache->next_slot];
    cache->next_slot = (cache->next_slot + 1u) % FNAF_TEXTURE_CACHE_SIZE;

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
