/*
 * fnaf_gfx.h - the software rasteriser.
 *
 * Only the operations that the renderer actually uses are here: a blit with
 * alpha and colour modulation, a solid rectangle, a scaled blit and a
 * textured rectangle.
 *
 * The blending is the reference's: straight alpha, so the source is
 * multiplied by its own alpha and the destination by the inverse
 * (D3DBLEND_SRCALPHA / D3DBLEND_INVSRCALPHA).
 */
#ifndef FNAF_GFX_H
#define FNAF_GFX_H

#include <stdint.h>

#include "fnaf_render_dispatch.h"

#ifdef __cplusplus
extern "C" {
#endif

/* A colour with straight alpha, 0..255 per channel. */
typedef struct {
    uint8_t r;
    uint8_t g;
    uint8_t b;
    uint8_t a;
} fnaf_color;

/* An image in BGRA8. */
typedef struct {
    uint32_t width;
    uint32_t height;
    uint32_t stride;    /* the row pitch in bytes */
    uint8_t *pixels;
    int      opaque;    /* 1 when every alpha is 255, so rows can be copied */
} fnaf_image;

/*
 * Blend one pixel into the destination. The source and the destination
 * are BGRA8.
 */
void fnaf_gfx_blend_pixel(uint8_t *dst, const uint8_t *src, fnaf_color tint);

/* Scalar reference implementation (Stage 3a, step 2). */
void fnaf_gfx_blend_pixel_scalar(uint8_t *dst, const uint8_t *src, fnaf_color tint);

/* Optimized implementation (SSE2 etc.); may be NULL if not available. */
void fnaf_gfx_blend_pixel_opt(uint8_t *dst, const uint8_t *src, fnaf_color tint);

/*
 * Blit a rectangle of a source image into a destination image.
 *
 * The source rectangle is given in source pixels, the destination
 * rectangle in destination pixels. A zero width or height does nothing.
 * The clipping is done against the destination.
 */
void fnaf_gfx_blit(fnaf_image *dst, const fnaf_image *src,
                   int32_t src_x, int32_t src_y, uint32_t src_w, uint32_t src_h,
                   int32_t dst_x, int32_t dst_y, fnaf_color tint);

/* Scalar reference implementation (Stage 3a, step 2). */
void fnaf_gfx_blit_scalar(fnaf_image *dst, const fnaf_image *src,
                   int32_t src_x, int32_t src_y, uint32_t src_w, uint32_t src_h,
                   int32_t dst_x, int32_t dst_y, fnaf_color tint);

/* Optimized implementation (SSE2 etc.); may be NULL if not available. */
void fnaf_gfx_blit_opt(fnaf_image *dst, const fnaf_image *src,
                   int32_t src_x, int32_t src_y, uint32_t src_w, uint32_t src_h,
                   int32_t dst_x, int32_t dst_y, fnaf_color tint);

/*
 * Blit a rectangle of a source image into a destination image, scaling
 * it. The sampling is nearest neighbour.
 */
void fnaf_gfx_blit_scaled(fnaf_image *dst, const fnaf_image *src,
                          uint32_t src_x, uint32_t src_y, uint32_t src_w, uint32_t src_h,
                          int32_t dst_x, int32_t dst_y, uint32_t dst_w, uint32_t dst_h,
                          fnaf_color tint);

/* Scalar reference implementation (Stage 3a, step 2). */
void fnaf_gfx_blit_scaled_scalar(fnaf_image *dst, const fnaf_image *src,
                          uint32_t src_x, uint32_t src_y, uint32_t src_w, uint32_t src_h,
                          int32_t dst_x, int32_t dst_y, uint32_t dst_w, uint32_t dst_h,
                          fnaf_color tint);

/* Optimized implementation (SSE2 etc.); may be NULL if not available. */
void fnaf_gfx_blit_scaled_opt(fnaf_image *dst, const fnaf_image *src,
                          uint32_t src_x, uint32_t src_y, uint32_t src_w, uint32_t src_h,
                          int32_t dst_x, int32_t dst_y, uint32_t dst_w, uint32_t dst_h,
                          fnaf_color tint);

/* Fill a rectangle with a colour. */
void fnaf_gfx_fill_rect(fnaf_image *dst, int32_t x, int32_t y,
                         uint32_t width, uint32_t height, fnaf_color color);

/* Scalar reference implementation (Stage 3a, step 2). */
void fnaf_gfx_fill_rect_scalar(fnaf_image *dst, int32_t x, int32_t y,
                         uint32_t width, uint32_t height, fnaf_color color);

/* Optimized implementation (SSE2 etc.); may be NULL if not available. */
void fnaf_gfx_fill_rect_opt(fnaf_image *dst, int32_t x, int32_t y,
                         uint32_t width, uint32_t height, fnaf_color color);

/* Fill the whole image with a colour. */
void fnaf_gfx_clear(fnaf_image *dst, fnaf_color color);

#ifdef __cplusplus
}
#endif

#endif /* FNAF_GFX_H */