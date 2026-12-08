/*
 * fnaf_gop.c - graphics output via the UEFI GOP protocol.
 *
 * The game always renders into its own BGRA8 buffer. This module copies that
 * buffer to the screen. Two paths exist:
 *
 *   - the fast path: the framebuffer can be written directly when the mode
 *     is a plain BGRx/RGBx 32-bit format and the framebuffer base is usable;
 *   - the portable path: everything else goes through GOP->Blt with
 *     EfiBltBufferToVideo.
 *
 * The blit path is the default because some firmware only exposes blit
 * modes; direct framebuffer access is only an optimisation.
 */
#include <Uefi.h>
#include "fnaf_uefi.h"
#include <Protocol/GraphicsOutput.h>

#include "../platform/platform.h"
#include "fnaf_gop.h"
#include "fnaf_log.h"
#include "../../core/include/fnaf_libc.h"
#include "fnaf_mem.h"

#include <stdint.h>

/* snprintf comes from the freestanding runtime, not from libc. */
#define snprintf fnaf_snprintf

/* The platform allocator is the single allocator layer. */
#define fnaf_uefi_alloc(bytes, alignment) fnaf_alloc((bytes), (alignment))

#define FNAF_GOP_MAX_MODES 64

typedef struct {
    EFI_GRAPHICS_OUTPUT_PROTOCOL *gop;
    EFI_GRAPHICS_OUTPUT_MODE_INFORMATION *mode;
    uint32_t                      mode_index;
    uint32_t                      width;
    uint32_t                      height;
    uint32_t                      pitch;
    uint32_t                      pixel_format;   /* EFI_GRAPHICS_PIXEL_FORMAT */
    int                           have_saved_mode;
    int                           own_mode_info;
    uint32_t                      saved_mode_index;

    /* Last geometry the letterbox was filled for. */
    uint32_t                      bars_width;
    uint32_t                      bars_height;

    /* Scratch buffer for the scaled blit. */
    uint8_t                      *scaled;
    uint32_t                      scaled_width;
    uint32_t                      scaled_height;

    /* Precomputed x -> source x mapping table for scaled blits.
     * Only used when content width != target width. */
    uint32_t                     *scale_x_table;
    uint32_t                     *scale_y_table;
    uint32_t                      scale_table_width;

    /* Dirty row tracking for delta Blt (Stage 3a step 10). */
    int                           dirty_active;
    uint32_t                      dirty_row_min;
    uint32_t                      dirty_row_max;
} fnaf_gop_state;

static fnaf_gop_state g_gop;

/* ------------------------------------------------------------------ */

/*
 * UEFI 2.11 defines four pixel formats: two 8-bit-per-colour layouts, a
 * bit mask layout and the blit-only layout. The 32-bit RGBx/BGRx layouts of
 * earlier revisions are expressed as PixelBitMask with an explicit mask.
 */
static const char *fnaf_pixel_format_name(uint32_t format) {
    switch (format) {
    case PixelRedGreenBlueReserved8BitPerColor: return "RGB8";
    case PixelBlueGreenRedReserved8BitPerColor: return "BGR8";
    case PixelBitMask:                         return "BitMask";
    case PixelBltOnly:                         return "BltOnly";
    default:                                   return "Unknown";
    }
}

static uint32_t fnaf_mode_native_width(const EFI_GRAPHICS_OUTPUT_MODE_INFORMATION *info) {
    if (info->HorizontalResolution > 0u) {
        return info->HorizontalResolution;
    }
    return 0u;
}

static uint32_t fnaf_mode_native_height(const EFI_GRAPHICS_OUTPUT_MODE_INFORMATION *info) {
    if (info->VerticalResolution > 0u) {
        return info->VerticalResolution;
    }
    return 0u;
}

/*
 * Describe one mode in a static rotating set of buffers, so that the log
 * can print them without allocating.
 */
static const char *fnaf_describe_mode(uint32_t index) {
    static char     buffers[8][192];
    static uint32_t next;
    char           *out = buffers[next];
    EFI_GRAPHICS_OUTPUT_MODE_INFORMATION *info;
    UINTN                                 size = 0u;

    next = (next + 1u) % 8u;

    if (index >= g_gop.gop->Mode->MaxMode) {
        return NULL;
    }
    if (g_gop.gop->QueryMode(g_gop.gop, index, &size, NULL) != EFI_SUCCESS || size == 0u) {
        return NULL;
    }
    info = (EFI_GRAPHICS_OUTPUT_MODE_INFORMATION *)fnaf_uefi_alloc(size, 64u);
    if (info == NULL) {
        return NULL;
    }
    {
        EFI_GRAPHICS_OUTPUT_MODE_INFORMATION *queried = info;

        if (g_gop.gop->QueryMode(g_gop.gop, index, &size, &queried) != EFI_SUCCESS) {
            fnaf_free(info, size);
            return NULL;
        }
        info = queried;
    }

    {
        uint32_t width  = fnaf_mode_native_width(info);
        uint32_t height = fnaf_mode_native_height(info);
        int      written;

        written = snprintf(out, 192u,
                           "mode %u: %ux%u pitch=%u format=%s",
                           (unsigned)index, (unsigned)width, (unsigned)height,
                           (unsigned)info->PixelsPerScanLine,
                           fnaf_pixel_format_name(info->PixelFormat));
        if (written < 0) {
            out[0] = '\0';
        }
    }
    fnaf_free(info, size);
    return out;
}

uint32_t fnaf_gop_mode_count(void) {
    if (g_gop.gop == NULL || g_gop.gop->Mode == NULL) {
        return 0u;
    }
    return g_gop.gop->Mode->MaxMode;
}

const char *fnaf_gop_mode_info(uint32_t index) {
    return fnaf_describe_mode(index);
}

/* ------------------------------------------------------------------ */

EFI_STATUS fnaf_gop_init(void) {
    EFI_STATUS                      status;
    EFI_GRAPHICS_OUTPUT_PROTOCOL   *gop = NULL;
    EFI_GRAPHICS_OUTPUT_MODE_INFORMATION *mode;
    uint32_t                        index;
    uint32_t                        best = 0u;
    uint32_t                        best_score = 0u;

    status = g_fnaf_bs->LocateProtocol(&gEfiGraphicsOutputProtocolGuid, NULL, (VOID **)&gop);
    if (status != EFI_SUCCESS) {
        fnaf_log_write("GOP: protocol not found");
        return status;
    }
    if (gop == NULL || gop->Mode == NULL) {
        fnaf_log_write("GOP: protocol has no Mode");
        return EFI_NOT_FOUND;
    }

    g_gop.gop = gop;

    /* Enumerate every mode into the log, as the spec requires. */
    fnaf_log_printf("GOP: firmware reports %u modes", (unsigned)gop->Mode->MaxMode);
    for (index = 0u; index < gop->Mode->MaxMode && index < FNAF_GOP_MAX_MODES; index++) {
        const char *text = fnaf_describe_mode(index);
        if (text != NULL) {
            fnaf_log_printf("GOP: %s", text);
        }
    }

    /* Prefer the current mode if it is usable, otherwise pick the largest
     * resolution that is at least as large as the internal frame buffer.
     * A native 1280x720 mode is preferred since it avoids any scaling. */
    mode = &gop->Mode->Info[gop->Mode->Mode];
    best = gop->Mode->Mode;
    best_score = 0u;
    if (mode != NULL && fnaf_mode_native_width(mode) >= 640u &&
        fnaf_mode_native_height(mode) >= 360u) {
        /* Score current mode; prefer exact 1280x720 match. */
        best_score = fnaf_mode_native_width(mode) * fnaf_mode_native_height(mode);
        if ((fnaf_mode_native_width(mode) == 1280u) &&
            (fnaf_mode_native_height(mode) == 720u)) {
            best_score += 1000000u;   /* bonus for native match */
        }
        best = gop->Mode->Mode;
    }
    for (index = 0u; index < gop->Mode->MaxMode; index++) {
        EFI_GRAPHICS_OUTPUT_MODE_INFORMATION *candidate = &gop->Mode->Info[index];
        uint32_t width;
        uint32_t height;
        uint32_t score;

        if (candidate == NULL) {
            continue;
        }
        width = fnaf_mode_native_width(candidate);
        height = fnaf_mode_native_height(candidate);
        if (width == 0u || height == 0u) {
            continue;
        }
        score = width * height;
        if ((width == 1280u) && (height == 720u)) {
            score += 1000000u;   /* bonus for native match */
        }
        if (score > best_score) {
            best_score = score;
            best = index;
        }
    }

    g_gop.mode_index = best;
    g_gop.saved_mode_index = gop->Mode->Mode;
    g_gop.have_saved_mode = 1;
    if (best != gop->Mode->Mode) {
        status = gop->SetMode(gop, best);
        if (status != EFI_SUCCESS) {
            fnaf_log_printf("GOP: SetMode(%u) failed, keeping current mode", (unsigned)best);
            g_gop.mode_index = gop->Mode->Mode;
        }
    }

    mode = gop->Mode->Info;
    if (mode == NULL) {
        mode = (EFI_GRAPHICS_OUTPUT_MODE_INFORMATION *)fnaf_uefi_alloc(
            sizeof(EFI_GRAPHICS_OUTPUT_MODE_INFORMATION), 64u);
        if (mode == NULL) {
            fnaf_log_write("GOP: cannot allocate the mode information");
            return EFI_OUT_OF_RESOURCES;
        }
        g_gop.own_mode_info = 1;
    }

    g_gop.mode = mode;
    g_gop.width = fnaf_mode_native_width(mode);
    g_gop.height = fnaf_mode_native_height(mode);
    g_gop.pitch = mode->PixelsPerScanLine;
    g_gop.pixel_format = mode->PixelFormat;

    fnaf_log_printf("GOP: selected mode %u %ux%u pitch=%u format=%s",
                    (unsigned)g_gop.mode_index, (unsigned)g_gop.width,
                    (unsigned)g_gop.height, (unsigned)g_gop.pitch,
                    fnaf_pixel_format_name(g_gop.pixel_format));

    if (g_gop.width == 0u || g_gop.height == 0u) {
        fnaf_log_write("GOP: mode has no resolution");
        return EFI_NOT_FOUND;
    }

    /* Pre-allocate the scratch buffer for the scaled blit. */
    g_gop.scaled_width = g_gop.width;
    g_gop.scaled_height = g_gop.height;
    g_gop.scaled = (uint8_t *)fnaf_uefi_alloc((size_t)g_gop.width * g_gop.height * sizeof(EFI_GRAPHICS_OUTPUT_BLT_PIXEL), 64u);
    if (g_gop.scaled == NULL) {
        fnaf_log_write("GOP: cannot allocate the blit buffer");
        return EFI_OUT_OF_RESOURCES;
    }

    g_gop.scale_table_width = 0u;
    g_gop.scale_x_table = NULL;
    g_gop.scale_y_table = NULL;
    if ((g_gop.width != 1280u) || (g_gop.height != 720u)) {
        g_gop.scale_table_width = 1280u;
        g_gop.scale_x_table = (uint32_t *)fnaf_uefi_alloc((size_t)1280u * sizeof(uint32_t), 4u);
        g_gop.scale_y_table = (uint32_t *)fnaf_uefi_alloc((size_t)720u * sizeof(uint32_t), 4u);
        if ((g_gop.scale_x_table != NULL) && (g_gop.scale_y_table != NULL)) {
            for (uint32_t x = 0u; x < 1280u; x++) {
                g_gop.scale_x_table[x] = (x * g_gop.width) / 1280u;
            }
            for (uint32_t y = 0u; y < 720u; y++) {
                g_gop.scale_y_table[y] = (y * g_gop.height) / 720u;
            }
            fnaf_log_printf("GOP: scaling %ux%u -> %ux%u with precomputed table",
                            (unsigned)1280u, (unsigned)720u,
                            (unsigned)g_gop.width, (unsigned)g_gop.height);
        } else {
            fnaf_log_write("GOP: cannot allocate scaling table");
            fnaf_free(g_gop.scale_x_table, 0u);
            fnaf_free(g_gop.scale_y_table, 0u);
            g_gop.scale_x_table = NULL;
            g_gop.scale_y_table = NULL;
        }
    }

    g_gop.bars_width = 0u;
    g_gop.bars_height = 0u;

    return EFI_SUCCESS;
}

void fnaf_gop_shutdown(void) {
    if (g_gop.gop != NULL && g_gop.have_saved_mode) {
        g_gop.gop->SetMode(g_gop.gop, g_gop.saved_mode_index);
    }
    fnaf_platform_free(g_gop.scaled);
    g_gop.scaled = NULL;
    fnaf_platform_free(g_gop.scale_x_table);
    g_gop.scale_x_table = NULL;
    fnaf_platform_free(g_gop.scale_y_table);
    g_gop.scale_y_table = NULL;
}

/* ------------------------------------------------------------------ */

/*
 * Fill the letterbox bars. Done only when the geometry changes, not every
 * frame, as the spec requires.
 */
static void fnaf_fill_bars(EFI_GRAPHICS_OUTPUT_BLT_PIXEL *target,
                           uint32_t target_width, uint32_t target_height,
                           uint32_t content_width, uint32_t content_height) {
    uint32_t x;
    uint32_t y;

    if ((content_width == target_width) && (content_height == target_height)) {
        return;
    }

    for (y = 0u; y < target_height; y++) {
        EFI_GRAPHICS_OUTPUT_BLT_PIXEL *row = target + (size_t)y * target_width;

        for (x = 0u; x < target_width; x++) {
            int inside = (x < content_width) && (y < content_height);

            if (!inside) {
                row[x].Blue = 0u;
                row[x].Green = 0u;
                row[x].Red = 0u;
                row[x].Reserved = 0xFFu;
            }
        }
    }
}

/* Scale the source BGRA8 buffer into the destination, nearest neighbour. */
static void fnaf_scale_bgra(const uint8_t *src, uint32_t src_w, uint32_t src_h,
                            EFI_GRAPHICS_OUTPUT_BLT_PIXEL *dst,
                            uint32_t dst_w, uint32_t dst_h) {
    uint32_t x;
    uint32_t y;

    for (y = 0u; y < dst_h; y++) {
        uint32_t sy = (dst_h > 0u) ? (y * src_h / dst_h) : 0u;
        const uint8_t *src_row = src + (size_t)sy * src_w * 4u;
        EFI_GRAPHICS_OUTPUT_BLT_PIXEL *dst_row = dst + (size_t)y * dst_w;

        for (x = 0u; x < dst_w; x++) {
            uint32_t sx = (dst_w > 0u) ? (x * src_w / dst_w) : 0u;
            const uint8_t *pixel = src_row + (size_t)sx * 4u;

            dst_row[x].Blue = pixel[0];
            dst_row[x].Green = pixel[1];
            dst_row[x].Red = pixel[2];
            dst_row[x].Reserved = 0xFFu;
        }
    }
}

void fnaf_gop_present(const uint8_t *framebuffer, uint32_t width, uint32_t height) {
    EFI_GRAPHICS_OUTPUT_PROTOCOL  *gop = g_gop.gop;
    uint32_t                       content_width;
    uint32_t                       content_height;
    uint32_t                       offset_x;
    uint32_t                       offset_y;
    EFI_GRAPHICS_OUTPUT_BLT_PIXEL *target;

    if (gop == NULL || framebuffer == NULL) {
        return;
    }
    if (width == 0u || height == 0u) {
        return;
    }

    /* Letterbox: keep the aspect ratio, centred. */
    content_width = g_gop.width;
    content_height = g_gop.height;
    if (((uint64_t)width * content_height) > ((uint64_t)height * content_width)) {
        content_height = (uint32_t)((uint64_t)content_width * height / width);
    } else {
        content_width = (uint32_t)((uint64_t)content_height * width / height);
    }
    if (content_width > g_gop.width) {
        content_width = g_gop.width;
    }
    if (content_height > g_gop.height) {
        content_height = g_gop.height;
    }
    offset_x = (g_gop.width - content_width) / 2u;
    offset_y = (g_gop.height - content_height) / 2u;

    target = (EFI_GRAPHICS_OUTPUT_BLT_PIXEL *)g_gop.scaled;

    /* Fill the bars only when the geometry changed. */
    if ((content_width != g_gop.bars_width) || (content_height != g_gop.bars_height)) {
        fnaf_fill_bars(target, g_gop.width, g_gop.height, content_width, content_height);
        g_gop.bars_width = content_width;
        g_gop.bars_height = content_height;
    }

    /* Fast path: no scaling needed, copy directly row by row.
     * This is the common case when the GOP mode is exactly 1280x720. */
    if ((content_width == width) && (content_height == height)) {
        for (uint32_t y = 0u; y < content_height; y++) {
            const uint8_t *src_row = framebuffer + (size_t)y * width * 4u;
            EFI_GRAPHICS_OUTPUT_BLT_PIXEL *dst_row = target +
                ((size_t)(y + offset_y) * g_gop.width + offset_x);
            for (uint32_t x = 0u; x < content_width; x++) {
                const uint8_t *p = src_row + (size_t)x * 4u;
                dst_row[x].Blue = p[0];
                dst_row[x].Green = p[1];
                dst_row[x].Red = p[2];
                dst_row[x].Reserved = 0xFFu;
            }
        }
    } else if ((g_gop.scale_x_table != NULL) && (g_gop.scale_y_table != NULL)) {
        /* Scaling with precomputed table: no per-pixel division. */
        for (uint32_t y = 0u; y < content_height; y++) {
            uint32_t sy = g_gop.scale_y_table[y];
            const uint8_t *src_row = framebuffer + (size_t)sy * width * 4u;
            EFI_GRAPHICS_OUTPUT_BLT_PIXEL *dst_row = target +
                ((size_t)(y + offset_y) * g_gop.width + offset_x);
            for (uint32_t x = 0u; x < content_width; x++) {
                uint32_t sx = g_gop.scale_x_table[x];
                const uint8_t *p = src_row + (size_t)sx * 4u;
                dst_row[x].Blue = p[0];
                dst_row[x].Green = p[1];
                dst_row[x].Red = p[2];
                dst_row[x].Reserved = 0xFFu;
            }
        }
    } else {
        /* Fallback: use fnaf_scale_bgra with per-pixel division. */
        if ((content_width == width) && (content_height == height)) {
            for (uint32_t y = 0u; y < content_height; y++) {
                fnaf_scale_bgra(framebuffer + (size_t)y * width * 4u, width, 1u,
                                target + (size_t)(y + offset_y) * g_gop.width + offset_x,
                                width, 1u);
            }
        } else {
            static EFI_GRAPHICS_OUTPUT_BLT_PIXEL *scaled_pixels;
            static uint32_t                         scaled_pixels_size;

            {
                uint32_t needed = content_width * content_height;
                if (scaled_pixels_size < needed) {
                    EFI_GRAPHICS_OUTPUT_BLT_PIXEL *fresh =
                        (EFI_GRAPHICS_OUTPUT_BLT_PIXEL *)fnaf_uefi_alloc((size_t)needed * sizeof(*fresh), 64u);
                    if (fresh == NULL) {
                        fnaf_log_write("GOP: cannot allocate the scaling buffer");
                        return;
                    }
                    scaled_pixels = fresh;
                    scaled_pixels_size = needed;
                }
            }
            fnaf_scale_bgra(framebuffer, width, height, scaled_pixels, content_width, content_height);
            {
                uint32_t y;
                for (y = 0u; y < content_height; y++) {
                    fnaf_memcpy(target + (size_t)(y + offset_y) * g_gop.width + offset_x,
                           scaled_pixels + (size_t)y * content_width,
                           (size_t)content_width * sizeof(EFI_GRAPHICS_OUTPUT_BLT_PIXEL));
                }
            }
        }
    }

    gop->Blt(gop, target, EfiBltBufferToVideo, 0, 0, offset_x, offset_y,
             content_width, content_height, 0);
}
