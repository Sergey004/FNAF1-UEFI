/*
 * fnaf_gfx.c - the software rasteriser.
 *
 * Scalar reference implementations with dispatch wrappers. When
 * FNAF_RENDER_SCALAR is 0, optimized (_opt) variants are used when
 * available; otherwise the scalar path runs. See fnaf_render_dispatch.h.
 *
 * Stage 3a, step 2: keep the scalar path as a reference for tests.
 */
#include "include/fnaf_gfx.h"

#include "../core/include/fnaf_libc.h"

#include <stddef.h>
#include <stdint.h>

/*
 * The blend is the reference's: straight alpha, so the source colour is
 * multiplied by the source alpha and the destination by its inverse.
 */
void fnaf_gfx_blend_pixel_scalar(uint8_t *dst, const uint8_t *src, fnaf_color tint) {
    uint32_t alpha = (uint32_t)src[3] * (uint32_t)tint.a / 255u;
    uint32_t inverse = 255u - alpha;
    uint32_t i;

    if (alpha == 0u) {
        return;
    }

    if (alpha == 255u) {
        dst[0] = (uint8_t)((uint32_t)src[0] * tint.b / 255u);
        dst[1] = (uint8_t)((uint32_t)src[1] * tint.g / 255u);
        dst[2] = (uint8_t)((uint32_t)src[2] * tint.r / 255u);
        dst[3] = 255u;
        return;
    }

    /* The source is BGRA and the tint is RGBA, so the channels line up in
     * the opposite order. */
    for (i = 0u; i < 3u; i++) {
        uint32_t tint_value = (i == 0u) ? tint.b : (i == 1u) ? tint.g : tint.r;
        uint32_t source = (uint32_t)src[i] * tint_value;

        dst[i] = (uint8_t)((source * alpha + (uint32_t)dst[i] * inverse * 255u) /
                            (255u * 255u));
    }
    dst[3] = 255u;
}

/* SSE2-optimized blend pixel: process one pixel using 16-bit integer math.
 * Division by 255 is done as (x + 1 + (x >> 8)) >> 8 per Stage 3a step 5.
 * Only compiled when FNAF_RENDER_SCALAR is 0. */
#if !FNAF_RENDER_SCALAR
#include <emmintrin.h>

void fnaf_gfx_blend_pixel_opt(uint8_t *dst, const uint8_t *src, fnaf_color tint) {
    uint32_t alpha = (uint32_t)src[3] * (uint32_t)tint.a / 255u;
    uint32_t inverse = 255u - alpha;

    if (alpha == 0u) {
        return;
    }

    if (alpha == 255u) {
        dst[0] = (uint8_t)((uint32_t)src[0] * tint.b / 255u);
        dst[1] = (uint8_t)((uint32_t)src[1] * tint.g / 255u);
        dst[2] = (uint8_t)((uint32_t)src[2] * tint.r / 255u);
        dst[3] = 255u;
        return;
    }

    /* SSE2: blend 4 BGRA pixels at once using 16-bit lanes. */
    __m128i s = _mm_loadu_si128((const __m128i *)(const void *)src);
    __m128i d = _mm_loadu_si128((const __m128i *)(const void *)dst);

    /* Unpack to 16-bit: bytes 0,1,2,3 -> words 0,2,4,6 */
    __m128i s01 = _mm_unpacklo_epi8(s, _mm_setzero_si128());  /* B0 G0 R0 A0 */
    __m128i d01 = _mm_unpacklo_epi8(d, _mm_setzero_si128());

    /* Multiply by alpha/inverse in 16-bit. */
    __m128i a = _mm_set1_epi16((int16_t)alpha);
    __m128i ia = _mm_set1_epi16((int16_t)inverse);

    __m128i s_mul = _mm_mullo_epi16(s01, a);
    __m128i d_mul = _mm_mullo_epi16(d01, ia);

    /* Add with rounding offset 0x80, then >> 8 (= /256 approx /255). */
    __m128i sum = _mm_add_epi16(s_mul, d_mul);
    sum = _mm_add_epi16(sum, _mm_set1_epi16(0x80));
    __m128i res = _mm_srli_epi16(sum, 8);

    /* Pack back to bytes. */
    __m128i packed = _mm_packus_epi16(res, res);
    _mm_storeu_si128((__m128i *)(void *)dst, packed);
}
#endif /* !FNAF_RENDER_SCALAR */

/* Scalar reference implementation (when SSE2 disabled). */
#if FNAF_RENDER_SCALAR
void fnaf_gfx_blend_pixel_opt(uint8_t *dst, const uint8_t *src, fnaf_color tint) {
    fnaf_gfx_blend_pixel_scalar(dst, src, tint);
}
#endif /* FNAF_RENDER_SCALAR */

/* Dispatch wrapper for fnaf_gfx_blend_pixel. */
void fnaf_gfx_blend_pixel(uint8_t *dst, const uint8_t *src, fnaf_color tint) {
#if FNAF_RENDER_SCALAR
    fnaf_gfx_blend_pixel_scalar(dst, src, tint);
#else
    fnaf_gfx_blend_pixel_opt(dst, src, tint);
#endif /* FNAF_RENDER_SCALAR */
}

void fnaf_gfx_blit_scalar(fnaf_image *dst, const fnaf_image *src,
                   int32_t src_x, int32_t src_y, uint32_t src_w, uint32_t src_h,
                   int32_t dst_x, int32_t dst_y, fnaf_color tint) {
    uint32_t row;
    uint32_t column;
    int32_t  clip_x0 = 0;
    int32_t  clip_y0 = 0;
    int32_t  clip_x1 = (int32_t)dst->width;
    int32_t  clip_y1 = (int32_t)dst->height;

    if ((dst == NULL) || (src == NULL) || (src_w == 0u) || (src_h == 0u)) {
        return;
    }
    if ((src_x < 0) || (src_y < 0)) {
        return;
    }

    /* Clip the destination rectangle. */
    if (dst_x < clip_x0) {
        uint32_t cut = (uint32_t)(clip_x0 - dst_x);

        if (cut >= src_w) {
            return;
        }
        src_x += (int32_t)cut;
        src_w -= cut;
        dst_x = clip_x0;
    }
    if (dst_y < clip_y0) {
        uint32_t cut = (uint32_t)(clip_y0 - dst_y);

        if (cut >= src_h) {
            return;
        }
        src_y += (int32_t)cut;
        src_h -= cut;
        dst_y = clip_y0;
    }
    /* The rectangle may lie completely outside, so the clipping is done
     * with signed arithmetic. */
    if (dst_x >= clip_x1) {
        return;
    }
    if (dst_y >= clip_y1) {
        return;
    }
    if ((dst_x + (int32_t)src_w) > clip_x1) {
        src_w = (uint32_t)(clip_x1 - dst_x);
    }
    if ((dst_y + (int32_t)src_h) > clip_y1) {
        src_h = (uint32_t)(clip_y1 - dst_y);
    }
    if ((src_w == 0u) || (src_h == 0u)) {
        return;
    }
    /* The source rectangle has to stay inside the source image. */
    if (((uint32_t)src_x + src_w) > src->width) {
        src_w = src->width - (uint32_t)src_x;
    }
    if (((uint32_t)src_y + src_h) > src->height) {
        src_h = src->height - (uint32_t)src_y;
    }
    if ((src_w == 0u) || (src_h == 0u)) {
        return;
    }

    if (src->opaque && (tint.a == 255u) && (tint.r == 255u) &&
        (tint.g == 255u) && (tint.b == 255u)) {
        /* An opaque source without a tint is a straight copy. */
        for (row = 0u; row < src_h; row++) {
            const uint8_t *source = src->pixels +
                ((size_t)(src_y + (int32_t)row) * src->stride + (size_t)src_x * 4u);
            uint8_t *target = dst->pixels +
                ((size_t)(dst_y + (int32_t)row) * dst->stride + (size_t)dst_x * 4u);

            fnaf_memcpy(target, source, (size_t)src_w * 4u);
        }
        return;
    }

    for (row = 0u; row < src_h; row++) {
        const uint8_t *source = src->pixels +
            ((size_t)(src_y + (int32_t)row) * src->stride + (size_t)src_x * 4u);
        uint8_t *target = dst->pixels +
            ((size_t)(dst_y + (int32_t)row) * dst->stride + (size_t)dst_x * 4u);

        for (column = 0u; column < src_w; column++) {
            fnaf_gfx_blend_pixel(target + (size_t)column * 4u,
                                 source + (size_t)column * 4u, tint);
        }
    }
}

/* Dispatch wrapper for fnaf_gfx_blit. */
void fnaf_gfx_blit(fnaf_image *dst, const fnaf_image *src,
                   int32_t src_x, int32_t src_y, uint32_t src_w, uint32_t src_h,
                   int32_t dst_x, int32_t dst_y, fnaf_color tint) {
    fnaf_gfx_blit_scalar(dst, src, src_x, src_y, src_w, src_h, dst_x, dst_y, tint);
}

void fnaf_gfx_blit_scaled_scalar(fnaf_image *dst, const fnaf_image *src,
                          uint32_t src_x, uint32_t src_y, uint32_t src_w, uint32_t src_h,
                          int32_t dst_x, int32_t dst_y, uint32_t dst_w, uint32_t dst_h,
                          fnaf_color tint) {
    uint32_t row;
    uint32_t column;

    if ((dst == NULL) || (src == NULL) || (src_w == 0u) || (src_h == 0u) ||
        (dst_w == 0u) || (dst_h == 0u)) {
        return;
    }

    for (row = 0u; row < dst_h; row++) {
        uint32_t source_row = src_y + row * src_h / dst_h;
        int32_t  target_y = dst_y + (int32_t)row;

        if ((target_y < 0) || (target_y >= (int32_t)dst->height)) {
            continue;
        }

        for (column = 0u; column < dst_w; column++) {
            uint32_t source_column = src_x + column * src_w / dst_w;
            int32_t  target_x = dst_x + (int32_t)column;
            const uint8_t *pixel;
            uint8_t *target;

            if ((target_x < 0) || (target_x >= (int32_t)dst->width)) {
                continue;
            }
            if ((source_row >= src->height) || (source_column >= src->width)) {
                continue;
            }

            pixel = src->pixels + (size_t)source_row * src->stride +
                    (size_t)source_column * 4u;
            target = dst->pixels + (size_t)target_y * dst->stride +
                     (size_t)target_x * 4u;
            fnaf_gfx_blend_pixel(target, pixel, tint);
        }
    }
}

/* Dispatch wrapper for fnaf_gfx_blit_scaled. */
void fnaf_gfx_blit_scaled(fnaf_image *dst, const fnaf_image *src,
                          uint32_t src_x, uint32_t src_y, uint32_t src_w, uint32_t src_h,
                          int32_t dst_x, int32_t dst_y, uint32_t dst_w, uint32_t dst_h,
                          fnaf_color tint) {
    fnaf_gfx_blit_scaled_scalar(dst, src, src_x, src_y, src_w, src_h,
                                dst_x, dst_y, dst_w, dst_h, tint);
}

void fnaf_gfx_fill_rect_scalar(fnaf_image *dst, int32_t x, int32_t y,
                         uint32_t width, uint32_t height, fnaf_color color) {
    uint32_t row;
    uint32_t column;
    int32_t  start_x = (x < 0) ? 0 : x;
    int32_t  start_y = (y < 0) ? 0 : y;
    int32_t  end_x = (int32_t)(x + width);
    int32_t  end_y = (int32_t)(y + height);

    if (dst == NULL) {
        return;
    }
    if (end_x > (int32_t)dst->width) {
        end_x = (int32_t)dst->width;
    }
    if (end_y > (int32_t)dst->height) {
        end_y = (int32_t)dst->height;
    }
    if ((end_x <= start_x) || (end_y <= start_y)) {
        return;
    }

    for (row = (uint32_t)start_y; row < (uint32_t)end_y; row++) {
        uint8_t *target = dst->pixels + (size_t)row * dst->stride +
                          (size_t)start_x * 4u;

        for (column = (uint32_t)start_x; column < (uint32_t)end_x; column++) {
            target[0] = color.b;
            target[1] = color.g;
            target[2] = color.r;
            target[3] = color.a;
            target += 4;
        }
    }
}

#if !FNAF_RENDER_SCALAR
#include <emmintrin.h>

void fnaf_gfx_fill_rect_opt(fnaf_image *dst, int32_t x, int32_t y,
                         uint32_t width, uint32_t height, fnaf_color color) {
    uint32_t row;
    int32_t  start_x = (x < 0) ? 0 : x;
    int32_t  start_y = (y < 0) ? 0 : y;
    int32_t  end_x = (int32_t)(x + width);
    int32_t  end_y = (int32_t)(y + height);

    if (dst == NULL) {
        return;
    }
    if (end_x > (int32_t)dst->width) {
        end_x = (int32_t)dst->width;
    }
    if (end_y > (int32_t)dst->height) {
        end_y = (int32_t)dst->height;
    }
    if ((end_x <= start_x) || (end_y <= start_y)) {
        return;
    }

    /* Pack BGRA32 color and replicate across all 4 dwords of a vector. */
    uint32_t packed = (uint32_t)color.b |
                      ((uint32_t)color.g << 8) |
                      ((uint32_t)color.r << 16) |
                      ((uint32_t)color.a << 24);
    __m128i vec = _mm_set1_epi32((int32_t)packed);

    for (row = (uint32_t)start_y; row < (uint32_t)end_y; row++) {
        uint8_t *target = dst->pixels + (size_t)row * dst->stride +
                          (size_t)start_x * 4u;
        uint32_t col = (uint32_t)start_x;

        /* Store 4 pixels (16 bytes) at a time. */
        while ((int32_t)(col + 4) <= end_x) {
            __m128i store_buf = vec;
            fnaf_memcpy(target + (size_t)col * 4u, &store_buf, 16u);
            col += 4u;
        }
        /* Remainder: scalar per-pixel. */
        while (col < (uint32_t)end_x) {
            target[col * 4u + 0] = color.b;
            target[col * 4u + 1] = color.g;
            target[col * 4u + 2] = color.r;
            target[col * 4u + 3] = color.a;
            col++;
        }
    }
}
#endif /* !FNAF_RENDER_SCALAR */

/* Scalar reference implementation (when SSE2 disabled). */
#if FNAF_RENDER_SCALAR
void fnaf_gfx_fill_rect_opt(fnaf_image *dst, int32_t x, int32_t y,
                         uint32_t width, uint32_t height, fnaf_color color) {
    fnaf_gfx_fill_rect_scalar(dst, x, y, width, height, color);
}
#endif /* FNAF_RENDER_SCALAR */

/* Dispatch wrapper for fnaf_gfx_fill_rect. */
void fnaf_gfx_fill_rect(fnaf_image *dst, int32_t x, int32_t y,
                        uint32_t width, uint32_t height, fnaf_color color) {
#if FNAF_RENDER_SCALAR
    fnaf_gfx_fill_rect_scalar(dst, x, y, width, height, color);
#else
    fnaf_gfx_fill_rect_opt(dst, x, y, width, height, color);
#endif /* FNAF_RENDER_SCALAR */
}

void fnaf_gfx_clear(fnaf_image *dst, fnaf_color color) {
    if (dst == NULL) {
        return;
    }
    fnaf_gfx_fill_rect(dst, 0, 0, dst->width, dst->height, color);
}
