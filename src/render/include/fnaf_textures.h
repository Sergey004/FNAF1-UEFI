/*
 * fnaf_textures.h - the texture cache.
 *
 * The pak holds the textures compressed, so they are decoded into BGRA8
 * when they are first needed and kept for a while. A linear copy of the
 * whole pak would need about 1.2 GB, which is why the cache exists.
 */
#ifndef FNAF_TEXTURES_H
#define FNAF_TEXTURES_H

#include "../gfx/include/fnaf_gfx.h"
#include "../core/include/fnaf_pak.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * How many decoded textures are kept at the same time. The office view
 * touches about a dozen of them (the panorama, the fan, the doors, the
 * panels and the HUD), so a small cache would decode the panorama again
 * every frame.
 */
#define FNAF_TEXTURE_CACHE_SIZE 24

typedef struct {
    fnaf_image      image;
    const fnaf_pak_texture *entry;
    int             valid;
    int             pinned;   /* Stage 3a step 9: never evict pinned textures */
} fnaf_texture_slot;

typedef struct {
    fnaf_pak       *pak;
    fnaf_texture_slot slots[FNAF_TEXTURE_CACHE_SIZE];
    uint32_t       next_slot;
} fnaf_texture_cache;

/* Pin a texture so it is never evicted from the cache. Returns 0 on success. */
int fnaf_textures_pin(fnaf_texture_cache *cache, const char *name);

/* Set the cache up. Returns 0 on success. */
int fnaf_textures_init(fnaf_texture_cache *cache, fnaf_pak *pak);

/* Release the cache. */
void fnaf_textures_shutdown(fnaf_texture_cache *cache);

/*
 * Find a texture and decode it if it is not in the cache yet.
 *
 * Returns NULL if the texture does not exist or cannot be decoded. The
 * returned image stays valid until the cache is full and the slot is
 * reused.
 */
const fnaf_image *fnaf_textures_get(fnaf_texture_cache *cache, const char *name);

#ifdef __cplusplus
}
#endif

#endif /* FNAF_TEXTURES_H */
