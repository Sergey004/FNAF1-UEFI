/*
 * fnaf_pak.h - the reader for the original pak container.
 *
 * The container is big-endian by convention: the header fields are BE32
 * and the DXT blocks are stored in the pak's own word order. The decoder
 * follows the reference project exactly, so the textures look the same as
 * they do on the console.
 *
 * The pak is read as it is; there is no conversion step. The textures are
 * decoded into BGRA8 on demand, because a linear BGRA copy of the whole
 * pak would need about 1.2 GB.
 */
#ifndef FNAF_PAK_H
#define FNAF_PAK_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The texture formats of the pak. */
#define FNAF_TEXFMT_DXT1      0
#define FNAF_TEXFMT_A8R8G8B8  1
#define FNAF_TEXFMT_DXT5      2
#define FNAF_TEXFMT_ARGB      3

/* The sound formats of the pak. */
#define FNAF_SNDFMT_PCM       0

#define FNAF_PAK_NAME_LENGTH  64

typedef struct {
    char     name[FNAF_PAK_NAME_LENGTH];
    uint32_t format;
    uint32_t width;
    uint32_t height;
    uint32_t aligned_width;
    uint32_t aligned_height;
    uint64_t data_offset;
    uint32_t data_size;
} fnaf_pak_texture;

typedef struct {
    char     name[FNAF_PAK_NAME_LENGTH];
    uint32_t format;
    uint32_t sample_rate;
    uint32_t channels;
    uint32_t bits;
    uint64_t data_offset;
    uint32_t data_size;
} fnaf_pak_sound;

typedef struct {
    int      handle;            /* the platform file handle */
    uint32_t version;
    uint32_t texture_count;
    uint32_t sound_count;
    fnaf_pak_texture *textures;
    fnaf_pak_sound   *sounds;
} fnaf_pak;

/*
 * Open a pak. Returns 0 on success and -1 on failure.
 */
int fnaf_pak_open(fnaf_pak *pak, const char *path);

/* Close a pak and release its tables. */
void fnaf_pak_close(fnaf_pak *pak);

/* Find a texture by name, or NULL. */
const fnaf_pak_texture *fnaf_pak_find_texture(const fnaf_pak *pak, const char *name);

/* Find a sound by name, or NULL. */
const fnaf_pak_sound *fnaf_pak_find_sound(const fnaf_pak *pak, const char *name);

/*
 * Decode a texture into a BGRA8 buffer of width * height * 4 bytes.
 * Returns 0 on success.
 */
int fnaf_pak_decode_texture(const fnaf_pak *pak, const fnaf_pak_texture *texture,
                             uint8_t *dst);

/*
 * The number of bytes a decoded texture needs.
 */
size_t fnaf_pak_texture_bytes(const fnaf_pak_texture *texture);

/*
 * Read a sound and normalise it into little-endian PCM16.
 *
 * The normalisation is the reference's: the RIFF header is peeled off,
 * the byte order is decided by comparing the mean amplitude read both
 * ways, and 8-bit samples are expanded to 16-bit.
 *
 * Returns the number of bytes written, or -1 on failure. The sample rate
 * and the channel count are returned through the pointers.
 */
int64_t fnaf_pak_load_sound(const fnaf_pak *pak, const fnaf_pak_sound *sound,
                            uint8_t *dst, size_t dst_bytes,
                            uint32_t *sample_rate, uint32_t *channels);

#ifdef __cplusplus
}
#endif

#endif /* FNAF_PAK_H */
