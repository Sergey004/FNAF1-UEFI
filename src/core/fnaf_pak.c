/*
 * fnaf_pak.c - the reader for the original pak container.
 *
 * The decoding follows the reference project's verify_pak.py, which is
 * checked against the PNG dumps of the original game. The colours come out
 * in BGRA, which is the order the frame buffer uses.
 */
#include "include/fnaf_pak.h"

#include "../platform/platform.h"

#include <stddef.h>
#include <stdint.h>
#include "include/fnaf_libc.h"

#define FNAF_PAK_MAGIC 0x464E4146u /* 'FNAF' */

/* ------------------------------------------------------------------ */
/* Big-endian reads                                                    */
/* ------------------------------------------------------------------ */

static uint32_t fnaf_pak_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static uint16_t fnaf_pak_be16(const uint8_t *p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

static uint32_t fnaf_pak_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint16_t fnaf_pak_le16(const uint8_t *p) {
    return (uint16_t)((uint32_t)p[0] | ((uint32_t)p[1] << 8));
}

/* ------------------------------------------------------------------ */
/* Opening                                                             */
/* ------------------------------------------------------------------ */

static void fnaf_pak_copy_name(char *dst, const uint8_t *source, size_t limit) {
    size_t i = 0u;

    while ((i + 1u < limit) && (source[i] != '\0')) {
        dst[i] = (char)source[i];
        i++;
    }
    dst[i] = '\0';
}

int fnaf_pak_open(fnaf_pak *pak, const char *path) {
    uint8_t  header[32];
    uint8_t *entry = NULL;
    uint32_t entry_size;
    uint32_t i;

    fnaf_memset(pak, 0, sizeof(*pak));
    pak->handle = -1;

    pak->handle = fnaf_platform_file_open(path);
    if (pak->handle < 0) {
        return -1;
    }

    if (fnaf_platform_file_read(pak->handle, header, sizeof(header), 0u) !=
        (int64_t)sizeof(header)) {
        fnaf_pak_close(pak);
        return -1;
    }

    if (fnaf_pak_be32(header) != FNAF_PAK_MAGIC) {
        fnaf_pak_close(pak);
        return -1;
    }

    pak->version = fnaf_pak_be32(header + 4);
    pak->texture_count = fnaf_pak_be32(header + 8);
    pak->sound_count = fnaf_pak_be32(header + 12);

    if ((pak->version != 1u) && (pak->version != 2u)) {
        fnaf_pak_close(pak);
        return -1;
    }

    if (pak->texture_count > 0u) {
        pak->textures = (fnaf_pak_texture *)fnaf_platform_alloc(
            (size_t)pak->texture_count * sizeof(fnaf_pak_texture));
        if (pak->textures == NULL) {
            fnaf_pak_close(pak);
            return -1;
        }
    }

    if (pak->sound_count > 0u) {
        pak->sounds = (fnaf_pak_sound *)fnaf_platform_alloc(
            (size_t)pak->sound_count * sizeof(fnaf_pak_sound));
        if (pak->sounds == NULL) {
            fnaf_pak_close(pak);
            return -1;
        }
    }

    /* The texture table: nine words per entry. */
    if (pak->texture_count > 0u) {
        entry_size = 36u;
        entry = (uint8_t *)fnaf_platform_alloc((size_t)pak->texture_count * entry_size);
        if (entry == NULL) {
            fnaf_pak_close(pak);
            return -1;
        }
        if (fnaf_platform_file_read(pak->handle, entry,
                                    (size_t)pak->texture_count * entry_size, 32u) !=
            (int64_t)((size_t)pak->texture_count * entry_size)) {
            fnaf_platform_free(entry);
            fnaf_pak_close(pak);
            return -1;
        }

        for (i = 0u; i < pak->texture_count; i++) {
            const uint8_t *p = entry + (size_t)i * entry_size;
            fnaf_pak_texture *texture = &pak->textures[i];
            uint32_t name_offset = fnaf_pak_be32(p);

            texture->format = fnaf_pak_be32(p + 12);
            texture->width = fnaf_pak_be32(p + 16);
            texture->height = fnaf_pak_be32(p + 20);
            texture->aligned_width = fnaf_pak_be32(p + 24);
            texture->aligned_height = fnaf_pak_be32(p + 28);
            texture->data_offset = fnaf_pak_be32(p + 4);
            texture->data_size = fnaf_pak_be32(p + 8);

            if (name_offset != 0u) {
                char name[FNAF_PAK_NAME_LENGTH];

                if (fnaf_platform_file_read(pak->handle, name, sizeof(name), name_offset) > 0) {
                    fnaf_pak_copy_name(texture->name, (const uint8_t *)name,
                                       FNAF_PAK_NAME_LENGTH);
                }
            }
        }
        fnaf_platform_free(entry);
        entry = NULL;
    }

    /*
     * The sound table: eight words in version 1 and nine in version 2, the
     * extra word being the bit depth.
     */
    if (pak->sound_count > 0u) {
        uint64_t table_offset = 32u + (uint64_t)pak->texture_count * 36u;

        entry_size = (pak->version >= 2u) ? 36u : 32u;
        entry = (uint8_t *)fnaf_platform_alloc((size_t)pak->sound_count * entry_size);
        if (entry == NULL) {
            fnaf_pak_close(pak);
            return -1;
        }
        if (fnaf_platform_file_read(pak->handle, entry,
                                    (size_t)pak->sound_count * entry_size,
                                    table_offset) !=
            (int64_t)((size_t)pak->sound_count * entry_size)) {
            fnaf_platform_free(entry);
            fnaf_pak_close(pak);
            return -1;
        }

        for (i = 0u; i < pak->sound_count; i++) {
            const uint8_t *p = entry + (size_t)i * entry_size;
            fnaf_pak_sound *sound = &pak->sounds[i];
            uint32_t name_offset = fnaf_pak_be32(p);

            sound->format = fnaf_pak_be32(p + 12);
            sound->sample_rate = fnaf_pak_be32(p + 16);
            sound->channels = fnaf_pak_be32(p + 20);
            sound->bits = (pak->version >= 2u) ? fnaf_pak_be32(p + 24) : 16u;
            sound->data_offset = fnaf_pak_be32(p + 4);
            sound->data_size = fnaf_pak_be32(p + 8);

            if (name_offset != 0u) {
                char name[FNAF_PAK_NAME_LENGTH];

                if (fnaf_platform_file_read(pak->handle, name, sizeof(name), name_offset) > 0) {
                    fnaf_pak_copy_name(sound->name, (const uint8_t *)name,
                                       FNAF_PAK_NAME_LENGTH);
                }
            }
        }
        fnaf_platform_free(entry);
    }

    return 0;
}

void fnaf_pak_close(fnaf_pak *pak) {
    if (pak->textures != NULL) {
        fnaf_platform_free(pak->textures);
        pak->textures = NULL;
    }
    if (pak->sounds != NULL) {
        fnaf_platform_free(pak->sounds);
        pak->sounds = NULL;
    }
    if (pak->handle >= 0) {
        fnaf_platform_file_close(pak->handle);
        pak->handle = -1;
    }
}

const fnaf_pak_texture *fnaf_pak_find_texture(const fnaf_pak *pak, const char *name) {
    uint32_t i;

    if ((pak == NULL) || (name == NULL)) {
        return NULL;
    }
    for (i = 0u; i < pak->texture_count; i++) {
        if (fnaf_strcmp(pak->textures[i].name, name) == 0) {
            return &pak->textures[i];
        }
    }
    return NULL;
}

const fnaf_pak_sound *fnaf_pak_find_sound(const fnaf_pak *pak, const char *name) {
    uint32_t i;

    if ((pak == NULL) || (name == NULL)) {
        return NULL;
    }
    for (i = 0u; i < pak->sound_count; i++) {
        if (fnaf_strcmp(pak->sounds[i].name, name) == 0) {
            return &pak->sounds[i];
        }
    }
    return NULL;
}

/* ------------------------------------------------------------------ */
/* The DXT decoding                                                    */
/* ------------------------------------------------------------------ */

/*
 * Expand a 5/6/5 colour the way the GPU does, with bit replication.
 */
static void fnaf_pak_expand_565(uint16_t value, uint8_t *rgb) {
    uint8_t r = (uint8_t)(((value >> 11) & 31u) << 3);
    uint8_t g = (uint8_t)(((value >> 5) & 63u) << 2);
    uint8_t b = (uint8_t)((value & 31u) << 3);

    rgb[0] = (uint8_t)(r | (r >> 5));
    rgb[1] = (uint8_t)(g | (g >> 6));
    rgb[2] = (uint8_t)(b | (b >> 5));
}

/*
 * The four colours of a DXT block.
 *
 * A DXT1 block whose first colour is not larger than the second is in the
 * one-colour mode, where the third colour is transparent black. A DXT5
 * block always uses the two-colour interpolation.
 */
static void fnaf_pak_dxt_palette(const uint8_t *block, uint32_t offset,
                                  int always_interpolate, uint8_t palette[4][3]) {
    uint16_t c0 = fnaf_pak_be16(block + offset);
    uint16_t c1 = fnaf_pak_be16(block + offset + 2);
    uint8_t  first[3];
    uint8_t  second[3];
    int      i;

    fnaf_pak_expand_565(c0, first);
    fnaf_pak_expand_565(c1, second);

    palette[0][0] = first[0];
    palette[0][1] = first[1];
    palette[0][2] = first[2];
    palette[1][0] = second[0];
    palette[1][1] = second[1];
    palette[1][2] = second[2];

    if ((c0 <= c1) && !always_interpolate) {
        palette[2][0] = (uint8_t)((first[0] + second[0]) / 2);
        palette[2][1] = (uint8_t)((first[1] + second[1]) / 2);
        palette[2][2] = (uint8_t)((first[2] + second[2]) / 2);
        palette[3][0] = 0u;
        palette[3][1] = 0u;
        palette[3][2] = 0u;
    } else {
        for (i = 0; i < 3; i++) {
            palette[2][i] = (uint8_t)((2 * first[i] + second[i]) / 3);
            palette[3][i] = (uint8_t)((first[i] + 2 * second[i]) / 3);
        }
    }
}

/* The eight alpha values of a DXT5 block. */
static void fnaf_pak_dxt5_alpha_palette(const uint8_t *block, uint8_t palette[8]) {
    uint8_t a0 = block[0];
    uint8_t a1 = block[1];
    int     i;

    palette[0] = a0;
    palette[1] = a1;

    if (a0 > a1) {
        for (i = 0; i < 6; i++) {
            palette[2 + i] = (uint8_t)(((6 - i) * a0 + (1 + i) * a1) / 7);
        }
    } else {
        for (i = 0; i < 4; i++) {
            palette[2 + i] = (uint8_t)(((4 - i) * a0 + (1 + i) * a1) / 5);
        }
        palette[6] = 0u;
        palette[7] = 255u;
    }
}

/*
 * The 48-bit alpha index field of a DXT5 block. The pak stores the six
 * bytes in the reverse order, so the field is read big-endian.
 */
static uint64_t fnaf_pak_dxt5_alpha_indices(const uint8_t *block) {
    uint64_t value = 0u;
    int      i;

    for (i = 0; i < 6; i++) {
        value = (value << 8) | block[2 + i];
    }
    return value;
}

/* The 32-bit colour index field of a DXT block. */
static uint32_t fnaf_pak_dxt_color_indices(const uint8_t *block, uint32_t offset) {
    return fnaf_pak_be32(block + offset);
}

static void fnaf_pak_decode_dxt1_block(const uint8_t *block, uint8_t *dst,
                                       uint32_t stride) {
    uint8_t  palette[4][3];
    uint32_t indices = fnaf_pak_dxt_color_indices(block, 4u);
    int      row;
    int      column;

    fnaf_pak_dxt_palette(block, 0u, 0, palette);

    for (row = 0; row < 4; row++) {
        for (column = 0; column < 4; column++) {
            uint32_t index = (indices >> (2u * (uint32_t)(4 * row + column))) & 0x3u;
            uint8_t *pixel = dst + ((uint32_t)row * stride + (uint32_t)column) * 4u;

            pixel[0] = palette[index][2];
            pixel[1] = palette[index][1];
            pixel[2] = palette[index][0];
            pixel[3] = 255u;
        }
    }
}

static void fnaf_pak_decode_dxt5_block(const uint8_t *block, uint8_t *dst,
                                       uint32_t stride) {
    uint8_t  palette[4][3];
    uint8_t  alphas[8];
    uint64_t alpha_indices = fnaf_pak_dxt5_alpha_indices(block);
    uint32_t color_indices = fnaf_pak_dxt_color_indices(block, 12u);
    int      row;
    int      column;

    fnaf_pak_dxt_palette(block, 8u, 1, palette);
    fnaf_pak_dxt5_alpha_palette(block, alphas);

    for (row = 0; row < 4; row++) {
        for (column = 0; column < 4; column++) {
            uint32_t pixel_index = (uint32_t)(4 * row + column);
            uint32_t color = (color_indices >> (2u * pixel_index)) & 0x3u;
            uint32_t alpha = (uint32_t)((alpha_indices >> (3u * pixel_index)) & 0x7u);
            uint8_t *pixel = dst + ((uint32_t)row * stride + (uint32_t)column) * 4u;

            pixel[0] = palette[color][2];
            pixel[1] = palette[color][1];
            pixel[2] = palette[color][0];
            pixel[3] = alphas[alpha];
        }
    }
}

size_t fnaf_pak_texture_bytes(const fnaf_pak_texture *texture) {
    return (size_t)texture->width * texture->height * 4u;
}

int fnaf_pak_decode_texture(const fnaf_pak *pak, const fnaf_pak_texture *texture,
                             uint8_t *dst) {
    uint8_t *blocks = NULL;
    uint32_t block_size;
    uint32_t blocks_wide;
    uint32_t blocks_high;
    uint32_t block_y;
    uint32_t block_x;
    int      dxt5;

    if ((pak == NULL) || (texture == NULL) || (dst == NULL)) {
        return -1;
    }

    if (texture->format == FNAF_TEXFMT_A8R8G8B8) {
        /* The format is already BGRA in memory order. */
        int64_t read = fnaf_platform_file_read(pak->handle, dst,
                                               fnaf_pak_texture_bytes(texture),
                                               texture->data_offset);
        return (read == (int64_t)fnaf_pak_texture_bytes(texture)) ? 0 : -1;
    }

    if (texture->format == FNAF_TEXFMT_ARGB) {
        /* The 32-bit format is stored with the words byte-swapped. */
        int64_t read = fnaf_platform_file_read(pak->handle, dst,
                                               fnaf_pak_texture_bytes(texture),
                                               texture->data_offset);
        size_t  i;

        if (read != (int64_t)fnaf_pak_texture_bytes(texture)) {
            return -1;
        }
        for (i = 0u; (i + 3u) < fnaf_pak_texture_bytes(texture); i += 4u) {
            uint8_t temp = dst[i];

            dst[i] = dst[i + 3u];
            dst[i + 3u] = temp;
        }
        return 0;
    }

    dxt5 = (texture->format == FNAF_TEXFMT_DXT5);
    block_size = dxt5 ? 16u : 8u;


    blocks_wide = (texture->aligned_width + 3u) / 4u;
    blocks_high = (texture->aligned_height + 3u) / 4u;

    blocks = (uint8_t *)fnaf_platform_alloc((size_t)blocks_wide * blocks_high * block_size);
    if (blocks == NULL) {
        return -1;
    }

    if (fnaf_platform_file_read(pak->handle, blocks,
                                (size_t)blocks_wide * blocks_high * block_size,
                                texture->data_offset) !=
        (int64_t)((size_t)blocks_wide * blocks_high * block_size)) {
        fnaf_platform_free(blocks);
        return -1;
    }

    for (block_y = 0u; block_y < blocks_high; block_y++) {
        for (block_x = 0u; block_x < blocks_wide; block_x++) {
            uint32_t block_index = block_y * blocks_wide + block_x;
            const uint8_t *block = blocks + (size_t)block_index * block_size;
            uint32_t row;
            uint32_t column;

            for (row = 0u; row < 4u; row++) {
                uint32_t y = block_y * 4u + row;

                if (y >= texture->height) {
                    break;
                }
                for (column = 0u; column < 4u; column++) {
                    uint32_t x = block_x * 4u + column;
                    uint8_t tile[4 * 4 * 4];
                    uint8_t *target;

                    if (x >= texture->width) {
                        continue;
                    }

                    if (dxt5) {
                        fnaf_pak_decode_dxt5_block(block, tile, 4u);
                    } else {
                        fnaf_pak_decode_dxt1_block(block, tile, 4u);
                    }

                    target = dst + ((size_t)y * texture->width + x) * 4u;
                    fnaf_memcpy(target, tile + ((size_t)row * 4u + column) * 4u, 4u);
                }
            }
        }
    }

    fnaf_platform_free(blocks);
    return 0;
}

/* ------------------------------------------------------------------ */
/* The sound normalisation                                              */
/* ------------------------------------------------------------------ */

/*
 * Walk a RIFF/WAVE chunk list. The chunk sizes may be byte-swapped, so
 * the first size that fits inside the blob wins.
 */
static int fnaf_pak_riff_parse(const uint8_t *blob, uint32_t size,
                                uint32_t *data_offset, uint32_t *data_size,
                                uint32_t *channels, uint32_t *rate, uint32_t *bits) {
    uint32_t offset = 12u;

    if ((size < 12u) || (fnaf_memcmp(blob, "RIFF", 4) != 0) ||
        (fnaf_memcmp(blob + 8, "WAVE", 4) != 0)) {
        return 0;
    }

    while ((offset + 8u) <= size) {
        const uint8_t *tag = blob + offset;
        uint32_t size_le = fnaf_pak_le32(blob + offset + 4);
        uint32_t size_be = fnaf_pak_be32(blob + offset + 4);
        uint32_t chunk_size;
        uint32_t body;

        if (size_le <= (size - offset - 8u)) {
            chunk_size = size_le;
        } else if (size_be <= (size - offset - 8u)) {
            chunk_size = size_be;
        } else {
            return 0;
        }
        body = offset + 8u;

        if (fnaf_memcmp(tag, "fmt ", 4) == 0) {
            if ((body + 16u) <= size) {
                *channels = fnaf_pak_le16(blob + body + 2);
                *rate = fnaf_pak_le32(blob + body + 4);
                *bits = fnaf_pak_le16(blob + body + 14);
            }
        } else if (fnaf_memcmp(tag, "data", 4) == 0) {
            *data_offset = body;
            *data_size = chunk_size;
            return 1;
        }

        offset = body + chunk_size + (chunk_size & 1u);
    }

    return 0;
}

/*
 * The mean absolute amplitude of a buffer read as 16-bit samples. The
 * wrong byte order moves the near-uniform low bytes into the high
 * position and inflates the amplitude several times over, which is how
 * the byte order is decided.
 */
static double fnaf_pak_mean_amplitude(const uint8_t *blob, uint32_t size, int big_endian) {
    uint32_t count = size / 2u;
    uint32_t i;
    double   total = 0.0;

    if (count == 0u) {
        return 0.0;
    }
    for (i = 0u; i < count; i++) {
        int16_t value = big_endian
            ? (int16_t)fnaf_pak_be16(blob + i * 2u)
            : (int16_t)fnaf_pak_le16(blob + i * 2u);

        total += (value < 0) ? -(double)value : (double)value;
    }
    return total / (double)count;
}

int64_t fnaf_pak_load_sound(const fnaf_pak *pak, const fnaf_pak_sound *sound,
                            uint8_t *dst, size_t dst_bytes,
                            uint32_t *sample_rate, uint32_t *channels) {
    uint8_t *blob;
    uint32_t rate = sound->sample_rate;
    uint32_t channel_count = sound->channels;
    uint32_t bits = sound->bits;
    uint32_t data_offset = 0u;
    uint32_t data_size = 0u;
    int64_t  result;

    if ((pak == NULL) || (sound == NULL) || (dst == NULL)) {
        return -1;
    }
    if (sound->data_size == 0u) {
        return 0;
    }

    blob = (uint8_t *)fnaf_platform_alloc(sound->data_size);
    if (blob == NULL) {
        return -1;
    }

    if (fnaf_platform_file_read(pak->handle, blob, sound->data_size,
                                sound->data_offset) != (int64_t)sound->data_size) {
        fnaf_platform_free(blob);
        return -1;
    }

    /* Peel off the RIFF header if there is one. */
    if (fnaf_pak_riff_parse(blob, sound->data_size, &data_offset, &data_size,
                            &channel_count, &rate, &bits)) {
        const uint8_t *payload = blob + data_offset;

        if (data_size > sound->data_size) {
            data_size = sound->data_size;
        }

        if (bits == 8u) {
            /* Expand the 8-bit samples to 16-bit. */
            uint32_t i;

            if ((size_t)data_size * 2u > dst_bytes) {
                fnaf_platform_free(blob);
                return -1;
            }
            for (i = 0u; i < data_size; i++) {
                int16_t value = (int16_t)(((int)payload[i] - 128) << 8);

                dst[i * 2u + 0u] = (uint8_t)((uint16_t)value & 0xFFu);
                dst[i * 2u + 1u] = (uint8_t)(((uint16_t)value >> 8) & 0xFFu);
            }
            result = (int64_t)data_size * 2;
        } else {
            uint32_t count;
            uint32_t i;
            int      swap;

            count = data_size / 2u;
            if ((size_t)count * 2u > dst_bytes) {
                fnaf_platform_free(blob);
                return -1;
            }

            swap = fnaf_pak_mean_amplitude(payload, count * 2u, 1) >
                   fnaf_pak_mean_amplitude(payload, count * 2u, 0) * 1.5;

            for (i = 0u; i < count; i++) {
                uint16_t value = swap ? fnaf_pak_be16(payload + i * 2u)
                                      : fnaf_pak_le16(payload + i * 2u);

                dst[i * 2u + 0u] = (uint8_t)(value & 0xFFu);
                dst[i * 2u + 1u] = (uint8_t)((value >> 8) & 0xFFu);
            }
            result = (int64_t)count * 2;
        }
    } else {
        /* No RIFF header: the payload is the sound itself. */
        if (bits == 8u) {
            uint32_t i;

            if ((size_t)sound->data_size * 2u > dst_bytes) {
                fnaf_platform_free(blob);
                return -1;
            }
            for (i = 0u; i < sound->data_size; i++) {
                int16_t value = (int16_t)(((int)blob[i] - 128) << 8);

                dst[i * 2u + 0u] = (uint8_t)((uint16_t)value & 0xFFu);
                dst[i * 2u + 1u] = (uint8_t)(((uint16_t)value >> 8) & 0xFFu);
            }
            result = (int64_t)sound->data_size * 2;
        } else {
            uint32_t count = sound->data_size / 2u;
            uint32_t i;
            int      swap;

            if ((size_t)count * 2u > dst_bytes) {
                fnaf_platform_free(blob);
                return -1;
            }
            swap = fnaf_pak_mean_amplitude(blob, count * 2u, 1) >
                   fnaf_pak_mean_amplitude(blob, count * 2u, 0) * 1.5;

            for (i = 0u; i < count; i++) {
                uint16_t value = swap ? fnaf_pak_be16(blob + i * 2u)
                                      : fnaf_pak_le16(blob + i * 2u);

                dst[i * 2u + 0u] = (uint8_t)(value & 0xFFu);
                dst[i * 2u + 1u] = (uint8_t)((value >> 8) & 0xFFu);
            }
            result = (int64_t)count * 2;
        }
    }

    fnaf_platform_free(blob);

    if (sample_rate != NULL) {
        *sample_rate = rate;
    }
    if (channels != NULL) {
        *channels = channel_count;
    }
    return result;
}
