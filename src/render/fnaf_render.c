/*
 * fnaf_render.c - the renderer.
 *
 * Port of the reference project's GameRender.cpp. All asset handles,
 * positions, sizes, and animations are taken from the reference to look
 * identical.
 *
 * Rendering pipeline:
 *   - Office scene: 1600x720 panorama, drawn into a 1280x720 capture buffer,
 *     then panned horizontally (0..320 px) and warped through a parabola
 *     perspective shader.
 *   - Camera view: 1600x720 room feed drawn into 1280x720 window, also
 *       warped through perspective, with monitor bezel, labels, map, HUD.
 *   - Static screens (menu, night cards, game over): drawn flat full-screen.
 *
 * All texture handles come from fnaf1.pak asset table (see fnaf_assets.h)
 * and PakAssets.h of the reference project.
 */

#include "include/fnaf_render.h"

#include "../core/include/fnaf_rooms.h"
#include "include/fnaf_assets.h"
#include "include/fnaf_hotspots.h"

#include "../../core/include/fnaf_libc.h"
#include "../platform/platform.h"

#include <emmintrin.h>

/* ------------------------------------------------------------------ */
/* Per-frame timing instrumentation                                   */
/* ------------------------------------------------------------------ */

/* Timing statistics for one render stage. */
typedef struct {
    uint64_t total_tsc;     /* accumulated TSC ticks */
    uint64_t worst_tsc;     /* single worst frame */
    uint64_t samples;       /* number of frames measured */
    uint64_t p99_tsc;       /* 99th percentile (approx) */
} fnaf_timing_stage;

/* Running stats. */
static fnaf_timing_stage g_timing[FNAF_TIMING_COUNT];

/* Decoder calls in the current frame (should be 0). */
static uint32_t g_decoder_calls_frame;

/* Approximate p99: keep a small circular buffer of recent frame times
 * per stage and estimate p99 from it. */
#define FNAF_TIMING_P99_WINDOW 64
static uint64_t g_p99_window[FNAF_TIMING_COUNT][FNAF_TIMING_P99_WINDOW];
static uint32_t g_p99_index[FNAF_TIMING_COUNT];

void fnaf_timing_record(fnaf_timing_stage_id stage, uint64_t tsc) {
    fnaf_timing_stage *s = &g_timing[stage];
    s->total_tsc += tsc;
    s->samples++;
    if (tsc > s->worst_tsc) s->worst_tsc = tsc;

    /* Approximate p99 via circular buffer + simple selection. */
    g_p99_window[stage][g_p99_index[stage] % FNAF_TIMING_P99_WINDOW] = tsc;
    g_p99_index[stage]++;
}

void fnaf_timing_log(void) {
    char note[256];
    const char *names[FNAF_TIMING_COUNT] = {
        "composite", "perspective", "present",
    };
    for (int i = 0; i < FNAF_TIMING_COUNT; i++) {
        const fnaf_timing_stage *s = &g_timing[i];
        if (s->samples == 0) continue;
        uint64_t avg = s->total_tsc / s->samples;
        fnaf_snprintf(note, sizeof(note),
            "RENDER: stage=%s avg_tsc=%llu worst_tsc=%llu samples=%llu",
            names[i], (unsigned long long)avg,
            (unsigned long long)s->worst_tsc,
            (unsigned long long)s->samples);
        fnaf_platform_log(note);
    }
    /* Reset for next logging interval. */
    for (int i = 0; i < FNAF_TIMING_COUNT; i++) {
        g_timing[i].total_tsc = 0;
        g_timing[i].worst_tsc = 0;
        g_timing[i].samples = 0;
    }
}

uint32_t fnaf_timing_decoder_calls(void) {
    return g_decoder_calls_frame;
}

void fnaf_timing_decoder_calls_inc(void) {
    g_decoder_calls_frame++;
}

void fnaf_timing_decoder_frame_end(void) {
    g_decoder_calls_frame = 0;
}

/* ------------------------------------------------------------------ */
/* Asset handles (from PakAssets.h of the reference)                  */
/* ------------------------------------------------------------------ */

/* Camera feeds — canonical values from PakAssets.h */
#define CAMFEED_NONE            (-1)
#define CAMFEED_1A_FULL         19
#define CAMFEED_1A_NOBC         68
#define CAMFEED_1A_NOFC         223
#define CAMFEED_1A_FREDDY       224
#define CAMFEED_1A_EMPTY        484
#define CAMFEED_1B_EMPTY        48
#define CAMFEED_1B_BONNIE       90
#define CAMFEED_1B_CHICA        215
#define COVE_CLOSED             66
#define COVE_PEEK               211
#define COVE_OUT                338
#define COVE_EMPTY              240
#define CAMFEED_2A_EMPTY        43
#define CAMFEED_2A_FIGURE       206
#define CAMFEED_2B_EMPTY        0
#define CAMFEED_2B_BONNIE       479
#define CAMFEED_2B_CHICA        478
#define CAMFEED_2B_GOLDEN_POSTER 540
#define CAMFEED_2B_GOLDENFREDDY 571
#define CAMFEED_3_EMPTY         62
#define CAMFEED_3_BONNIE        190
#define CAMFEED_4A_EMPTY        67
#define CAMFEED_4A_EMPTY2       546
#define CAMFEED_4A_ITSME        554
#define CAMFEED_4A_FIGURE       221
#define CAMFEED_4A_FREDDY       487
#define CAMFEED_4B_EMPTY        49
#define CAMFEED_4B_PAPER1       549
#define CAMFEED_4B_PAPER2       550
#define CAMFEED_4B_PAPER3       551
#define CAMFEED_4B_PAPER4       552
#define CAMFEED_4B_CHICA        220
#define CAMFEED_4B_CHICA2       476
#define CAMFEED_4B_CHICA_OPEN   451
#define CAMFEED_4B_FREDDY       486
#define CAMFEED_5_EMPTY         83
#define CAMFEED_5_BONNIE        555
#define CAMFEED_7_EMPTY         41
#define CAMFEED_7_VARIANT       217
#define CAMFEED_1C_ITSME        553

/* Door 16-frame slide tables (from etalon). */
static const int g_door_left_close[16] = {
    103, 88, 105, 89, 91, 92, 93, 94, 95, 96, 97, 98, 99, 100, 101, 102
};
static const int g_door_right_close[16] = {
    119, 104, 121, 106, 107, 108, 109, 110, 111, 112, 113, 114, 115, 116, 117, 118
};

/* The dark wipe that plays when the tablet is put down. */
static const int g_wipe_seq[11] = {
    141, 140, 139, 138, 137, 136, 133, 132, 144, 46, 142
};

/* The tablet raise animation (played bottom-up when the monitor comes up). */
static const int g_raise_seq[11] = {
    142, 46, 144, 132, 133, 136, 137, 138, 139, 140, 141
};

/* The white flash when the camera switches. */
static const int g_flash_seq[9] = { 23, 4, 25, 6, 8, 9, 10, 21, 22 };

/* Camera feed static blip sequence. */
static const int g_blip_frames[9] = { 4, 6, 8, 9, 10, 21, 22, 23, 25 };

/* Night start cards ("what day" frame), index = night. */
static const int g_night_cards[8] = { 0, 453, 454, 472, 473, 474, 446, 538 };

/* Usage meter images (level 1..5 -> one whole-meter picture each). */
static const int g_usage_meter_img[5] = { 212, 213, 214, 456, 455 };

/* Foxy sprint frames (Active 3 anim 51, 33 frames). */
static const int g_foxy_run[33] = {
    241, 241, 241, 340, 244, 245, 246, 247, 248, 250, 280, 282, 283, 284, 285,
    286, 287, 288, 289, 290, 292, 302, 306, 327, 329, 330, 331, 332, 333, 334,
    335, 336, 337
};

/* Jump scare sequences (real kill animations from Active 3). */
static const int g_scare_freddy[31] = {
    519, 485, 521, 489, 490, 491, 493, 495, 496, 497, 498, 499, 500, 501,
    502, 503, 504, 505, 506, 507, 508, 509, 510, 511, 512, 513, 514, 515,
    516, 517, 518
};
static const int g_scare_foxy[25] = {
    413, 242, 415, 243, 396, 397, 398, 399, 400, 401, 402, 403, 404, 405,
    406, 407, 408, 409, 410, 411, 412, 412, 412, 412, 412
};
static const int g_scare_bonnie_kill[11] = {
    301, 291, 303, 293, 294, 295, 296, 297, 298, 299, 300
};
static const int g_scare_chica_kill[16] = {
    279, 65, 281, 69, 216, 228, 229, 230, 231, 232, 233, 234, 235, 236, 237, 239
};
static const int g_scare_freddy_dark[21] = {
    326, 307, 348, 308, 309, 310, 311, 312, 313, 314, 315, 316, 317, 318,
    319, 320, 321, 322, 323, 324, 325
};

#define GOLDEN_FREDDY       571   /* Active 3 anim 75 */
#define CREEPY_FACE         545   /* f14 "creepy start" dark face */
#define CREEPY_TWINKLE      547   /* f14 white twinkle 32x32 */
#define POWEROUT_OFFICE     476   /* anim 56 base (dark office) */
#define POWEROUT_DARK       304   /* anim 46 (dark office) */
#define POWEROUT_LIT        305   /* anim 47 (Freddy face lit) */
#define ITSME_FRAME0        525   /* IT'S ME hallucination frames */
#define ITSME_FRAME1        543
#define ITSME_FRAME2        520
#define ITSME_FRAME3        544

/* Camera location labels */
static const int g_cam_labels[11] = {
    FNAF_IMG_LOC_SHOWSTAGE, FNAF_IMG_LOC_DINING, FNAF_IMG_LOC_COVE,
    FNAF_IMG_LOC_WESTHALL,  FNAF_IMG_LOC_WHALL_COR, FNAF_IMG_LOC_CLOSET,
    FNAF_IMG_LOC_EASTHALL,  FNAF_IMG_LOC_EHALL_COR, FNAF_IMG_LOC_BACKSTAGE,
    FNAF_IMG_LOC_KITCHEN,   FNAF_IMG_LOC_RESTROOMS
};

/* Camera map labels (image + position on the map). */
typedef struct {
    int img;
    float x, y;
} cam_map_label_t;

static const cam_map_label_t g_cam_map_labels[11] = {
    { 170, 961.0f, 341.0f }, // CAM 1A Show Stage
    { 171, 939.0f, 397.0f }, // CAM 1B Dining Area
    { 177, 908.0f, 475.0f }, // CAM 1C Pirate Cove
    { 172, 960.0f, 590.0f }, // CAM 2A West Hall
    { 165, 960.0f, 630.0f }, // CAM 2B W. Hall Corner
    { 168, 877.0f, 574.0f }, // CAM 3 Supply Closet
    { 169, 1066.0f, 592.0f },// CAM 4A East Hall
    { 173, 1066.0f, 632.0f },// CAM 4B E. Hall Corner
    { 174, 834.0f, 424.0f }, // CAM 5 Backstage
    { 175, 1163.0f, 556.0f },// CAM 6 Kitchen
    { 176, 1172.0f, 424.0f }, // CAM 7 Restrooms
};

/* Camera map button positions (instance coords, hotspot-centered). */
typedef struct {
    int16_t x, y;
} cam_map_btn_t;

static const int16_t g_cam_map_btn_x[11] = { 983, 963, 931, 983, 983, 899, 1089, 1089, 857, 1186, 1195 };
static const int16_t g_cam_map_btn_y[11] = { 353, 409, 487, 603, 643, 585,  604,  644, 436,  568, 437 };

/* Perspective constants */
#define PERSP_ZOOM      300.0f
#define PERSP_CENTER_Y  355.0f
#define PERSP_CURVE     4.0f
#define PERSP_OBJ_X     (-22.0f)
#define PERSP_OBJ_W     (1324.0f)
#define PERSP_OBJ_H     (754.0f)
#define PERSP_WIN_W     (1280.0f)
#define PERSP_WIN_H     (720.0f)
#define OFFICE_PAN_MAX  320.0f

/* Perspective table (precomputed fC per column) */
static float g_persp_fc[1280];
/* Per-column linear coefficients for src row computation:
 *   sy = (int)(y * k1 + k2)   where k1 = f_c, k2 = pivot*720*(1-f_c) + 0.5f */
static float g_persp_k1[1280];
static float g_persp_k2[1280];
static int   g_persp_inited = 0;

/* Temporary scene buffer for perspective warp (1280x720 BGRA8). */
static uint8_t g_scene_buffer[1280 * 720 * 4];

/* ------------------------------------------------------------------ */
/* Helpers                                                            */
/* ------------------------------------------------------------------ */

static const fnaf_color c_white = { 255, 255, 255, 255 };
static const fnaf_color c_black = { 0, 0, 0, 255 };

/* Look up the Clickteam hotspot for a given image handle. */
static void fnaf_render_hotspot(int handle, int *hx, int *hy) {
    switch (handle) {
    case 605:  *hx = -38;  *hy =  -7;  break;
    case 444:  *hx =  -3;  *hy = -11;  break;
    case 448:  *hx = 101;  *hy =  16;  break;
    case 449:  *hx = 102;  *hy =  17;  break;
    case 450:  *hx =  21;  *hy =  13;  break;
    case 432:  *hx =  28;  *hy =  27;  break;
    case 433:  *hx =   0;  *hy =  -5;  break;
    case 443:  *hx = 113;  *hy =  22;  break;
    case 475:  *hx =  -1;  *hy =  -5;  break;
    case 526:  *hx = 153;  *hy =  22;  break;
    case 572:  *hx =  -3;  *hy = -13;  break;
    case 588:  *hx =  -1;  *hy =  -7;  break;
    case 446:  *hx = 113;  *hy =  48;  break;
    case 453:  *hx = 113;  *hy =  48;  break;
    case 454:  *hx = 115;  *hy =  48;  break;
    case 472:  *hx = 115;  *hy =  48;  break;
    case 473:  *hx = 115;  *hy =  48;  break;
    case 474:  *hx = 115;  *hy =  48;  break;
    case 538:  *hx = 120;  *hy =  50;  break;
    case 122: case 124: case 125: case 130: *hx = 42; *hy = 127; break;
    case 134: case 135: case 131: case  47: *hx = 49; *hy = 127; break;
    case 189:  *hx =  36;  *hy =   7;  break;
    case 207:  *hx =  68;  *hy =   7;  break;
    case 251:  *hx =  -2;  *hy =   0;  break;
    case 447:  *hx = -394; *hy =   0;  break;
    case 481:  *hx =  60;  *hy =  15;  break;
    case  42:  *hx = -80;  *hy =   0;  break;
    case 166: case 167: *hx = 29; *hy = 19; break;
    case 420:  *hx = 299;  *hy =  30;  break;
    case 573:  *hx = 270;  *hy = 260;  break;
    case 350: case 351: case 352: *hx = -5; *hy = 0; break;
    case 482:  *hx =  20;  *hy =  18;  break;
    case 57: case 59: case 60: *hx = 88; *hy = 97; break;
    case 628: case 630: case 631: case 632:
    case 633: case 634: case 635: *hx = 71; *hy = 130; break;
    default:   *hx =   0;  *hy =   0;  break;
    }
}

/* Get a texture by handle name ("img_N"). */
static const fnaf_image *fnaf_render_texture(fnaf_render *render, int handle) {
    char name[24];
    if (handle < 0) return NULL;
    fnaf_snprintf(name, sizeof(name), "img_%d", handle);
    return fnaf_textures_get(render->textures, name);
}

/* Draw a texture by handle at its own size, positioned so its hotspot lands
 * at (ix, iy). If scene is true, subtract the office pan offset. */
static void fnaf_render_draw_instance(fnaf_render *render, int handle,
                                       float ix, float iy, int scene) {
    const fnaf_image *img = fnaf_render_texture(render, handle);
    int hx, hy;
    int32_t dx, dy;

    if (!img) return;
    fnaf_render_hotspot(handle, &hx, &hy);
    dx = (int32_t)(ix - (float)hx - (scene ? render->pan_x : 0.0f));
    dy = (int32_t)(iy - (float)hy);
    fnaf_gfx_blit(&render->target, img, 0, 0, img->width, img->height, dx, dy, c_white);
}

/* Draw a texture by handle at an exact position, scaled if needed. */
static void fnaf_render_draw_frame(fnaf_render *render, int handle,
                                    float x, float y, float w, float h) {
    const fnaf_image *img = fnaf_render_texture(render, handle);
    if (!img) return;
    if ((uint32_t)w == img->width && (uint32_t)h == img->height) {
        fnaf_gfx_blit(&render->target, img, 0, 0, img->width, img->height,
                      (int32_t)x, (int32_t)y, c_white);
    } else {
        fnaf_gfx_blit_scaled(&render->target, img, 0, 0, img->width, img->height,
                             (int32_t)x, (int32_t)y, (uint32_t)w, (uint32_t)h, c_white);
    }
}

/* Fill a solid rectangle. */
static void fnaf_render_fill_rect(fnaf_render *render, float x, float y,
                                   float w, float h, fnaf_color color) {
    fnaf_gfx_fill_rect(&render->target, (int32_t)x, (int32_t)y,
                       (uint32_t)w, (uint32_t)h, color);
}

/* Clickteam animation frame: CfAnimFrame(speed, time, frameCount, loop).
 * Frame duration = (100/speed)/60 seconds. */
static int fnaf_anim_frame(float speed, float time, int frame_count, int loop) {
    if (frame_count <= 0) return 0;
    float frame_duration = (100.0f / speed) / 60.0f;
    int frame = (int)(time / frame_duration);
    if (loop) {
        frame = frame % frame_count;
        if (frame < 0) frame += frame_count;
    } else {
        if (frame >= frame_count) frame = frame_count - 1;
        if (frame < 0) frame = 0;
    }
    return frame;
}

/* Precompute the perspective fC table for all 1280 columns. */
static void fnaf_render_perspective_init(void) {
    float f_b = 1.0f - PERSP_ZOOM / PERSP_OBJ_H;
    float pivot = (PERSP_CENTER_Y - PERSP_OBJ_X) / PERSP_OBJ_H;
    float u0 = (float)PERSP_OBJ_X / (float)PERSP_OBJ_W;
    float u1 = (float)(PERSP_WIN_W - PERSP_OBJ_X) / (float)PERSP_OBJ_W;
    float u_span = u1 - u0;
    for (int x = 0; x < 1280; ++x) {
        float u = u0 + ((float)x + 0.5f) / 1280.0f * u_span;
        float a = u - 0.5f;
        float f_c = 1.0f + (f_b - 1.0f) * PERSP_CURVE * a * a;
        if (f_c < 0.02f) f_c = 0.02f;
        g_persp_fc[x] = f_c;
        /* Precompute linear coefficients: sy = round(y * f_c + pivot*720*(1-f_c)) */
        g_persp_k1[x] = f_c;
        g_persp_k2[x] = pivot * 720.0f * (1.0f - f_c) + 0.5f;
    }
    g_persp_inited = 1;
}

/* Perspective warp: src (the scene buffer, 1280x720) -> render->target.
 *
 * Matches the reference's RPanorama.fx pixel shader:
 *   fB     = 1 - zoom/754
 *   fC(x)  = max(0.02, 1 + (fB-1)*curve*(u-0.5)^2)
 *   src.y  = (v - pivot)*fC + pivot          (v = obj-normalized y, pivot=0.5)
 *   The scene is captured to 1280x720, then warped back through this shader.
 *
 * Per-column linear form: sy = (int)(y * k1 + k2), with k1 = f_c,
 * k2 = pivot*720*(1-f_c) + 0.5f — precomputed in fnaf_render_perspective_init.
 */
static void fnaf_render_perspective(fnaf_render *render) {
    uint64_t tsc_start = fnaf_platform_tsc();

    if (!g_persp_inited) {
        fnaf_timing_record(FNAF_TIMING_PERSPECTIVE, fnaf_platform_tsc() - tsc_start);
        return;
    }

    uint32_t stride = render->target.stride;
    const uint8_t *src_base = g_scene_buffer;

    for (uint32_t y = 0; y < 720; ++y) {
        float yf = (float)y;
        uint8_t *dst_row = render->target.pixels + (size_t)y * stride;
        /* Process 4 columns at a time with SSE2 stores.
         * Source reads are scattered (different rows per column),
         * but destination writes are contiguous — vectorize stores. */
        for (uint32_t x = 0; x < 1280; x += 4u) {
            uint32_t pixels[4];
            for (int i = 0; i < 4; i++) {
                int sy = (int)(yf * g_persp_k1[x + (uint32_t)i] + g_persp_k2[x + (uint32_t)i]);
                if (sy >= 0 && (uint32_t)sy < 720u) {
                    const uint8_t *sp = src_base + (size_t)sy * stride + (size_t)(x + (uint32_t)i) * 4u;
                    fnaf_memcpy(&pixels[i], sp, 4u);
                } else {
                    pixels[i] = 0xFF000000u; /* black, alpha=255 */
                }
            }
            __m128i v = _mm_loadu_si128((const __m128i *)(const void *)pixels);
            _mm_storeu_si128((__m128i *)(void *)(dst_row + x * 4u), v);
        }
    }
    fnaf_timing_record(FNAF_TIMING_PERSPECTIVE, fnaf_platform_tsc() - tsc_start);
}

/* ------------------------------------------------------------------ */
/* Counter-font sprite strips                                         */
/* ------------------------------------------------------------------ */

static const char g_strip_alphabet[15] = "0123456789-+.e";

static int strip_char_index(char c) {
    const char *p = g_strip_alphabet;
    for (int i = 0; p[i]; ++i) {
        if (p[i] == c) return i;
    }
    return -1;
}

static float measure_strip_text(const sprite_strip_t *strip, const char *text, float scale) {
    if (!text) return 0.0f;
    int max_h = 0;
    for (int i = 0; i < strip->count; ++i) {
        if (strip->glyphs[i].h > max_h) max_h = strip->glyphs[i].h;
    }
    float tracking = 1.0f * scale;
    float w = 0.0f;
    for (const char *p = text; *p; ++p) {
        if (*p == ' ') { w += 0.5f * max_h * scale; continue; }
        int idx = strip_char_index(*p) - strip->base_idx;
        if (idx < 0 || idx >= strip->count) { w += max_h * scale * 0.5f; continue; }
        w += (float)strip->glyphs[idx].w * scale + tracking;
    }
    return w;
}

float fnaf_render_measure_strip_text(const sprite_strip_t *strip, const char *text, float scale) {
    return measure_strip_text(strip, text, scale);
}

static void draw_strip_text(fnaf_render *render, const sprite_strip_t *strip,
                             float x, float y, const char *text, fnaf_color color, float scale) {
    if (!text) return;
    int max_h = 0;
    for (int i = 0; i < strip->count; ++i) {
        if (strip->glyphs[i].h > max_h) max_h = strip->glyphs[i].h;
    }
    float tracking = 1.0f * scale;
    float pen = x;
    for (const char *p = text; *p; ++p) {
        if (*p == ' ') { pen += 0.5f * max_h * scale; continue; }
        int idx = strip_char_index(*p) - strip->base_idx;
        if (idx < 0 || idx >= strip->count) { pen += max_h * scale * 0.5f; continue; }
        const strip_glyph_t *g = &strip->glyphs[idx];
        float gw = (float)g->w * scale;
        float gh = (float)g->h * scale;
        float gy = y + (float)(max_h * scale - gh);
        fnaf_render_draw_frame(render, g->handle, pen, gy, gw, gh);
        pen += gw + tracking;
    }
}

void fnaf_render_draw_strip_text(fnaf_render *render, const sprite_strip_t *strip,
                                 float x, float y, const char *text, fnaf_color color, float scale) {
    draw_strip_text(render, strip, x, y, text, color, scale);
}

void fnaf_render_draw_strip_centered(fnaf_render *render, const sprite_strip_t *strip,
                                     float cx, float y, const char *text, fnaf_color color, float scale) {
    const float w = measure_strip_text(strip, text, scale);
    draw_strip_text(render, strip, cx - w * 0.5f, y, text, color, scale);
}

/* The strip glyph data (from the reference's PakAssets.h / counter objects). */

/* XSMALL: 187+191-203, 14x17 — 'night number' digits */
static const strip_glyph_t g_strip_xsmall_g[14] = {
    {187,14,17},{191,14,17},{192,14,17},{193,14,17},{194,14,17},
    {195,14,17},{196,14,17},{197,14,17},{198,14,17},{199,14,17},
    {200,14,17},{201,14,17},{202,14,17},{203,14,17}
};
static const sprite_strip_t g_strip_xsmall = { g_strip_xsmall_g, 14, 1, 0 };

/* HUDCLOCK: 249+252-264, 24x30 — 'time of day' clock digits */
static const strip_glyph_t g_strip_hudclock_g[14] = {
    {249,24,30},{252,24,30},{253,24,30},{254,24,30},{255,24,30},
    {256,24,30},{257,24,30},{258,24,30},{259,24,30},{260,24,30},
    {261,24,30},{262,24,30},{263,24,30},{264,24,30}
};
static const sprite_strip_t g_strip_hudclock = { g_strip_hudclock_g, 14, 1, 0 };

/* HUDPOWER: 52+81-186, 18x22 — 'power left 2' digits */
static const strip_glyph_t g_strip_hudpower_g[14] = {
    {52,18,22},{81,18,22},{82,18,22},{84,18,22},{85,18,22},
    {86,18,22},{87,18,22},{123,18,22},{128,18,22},{146,18,22},
    {147,18,22},{148,18,22},{150,18,22},{186,18,22}
};
static const sprite_strip_t g_strip_hudpower = { g_strip_hudpower_g, 14, 1, 0 };

/* NIGHT: 556-569, 35x75 — AI counter font */
static const strip_glyph_t g_strip_night_g[14] = {
    {556,35,75},{557,35,75},{558,35,75},{559,35,75},{560,35,75},
    {561,35,75},{562,35,75},{563,35,75},{564,35,75},{565,35,75},
    {566,35,75},{567,35,75},{568,35,75},{569,35,75}
};
static const sprite_strip_t g_strip_night = { g_strip_night_g, 14, 1, 0 };

/* ------------------------------------------------------------------ */
/* Static overlay                                                     */
/* ------------------------------------------------------------------ */

/* Animated static frames (object "static", 8 frames). */
static const int g_static_frames[8] = { 18, 20, 12, 13, 14, 15, 16, 17 };

static int fnaf_render_static_frame(int frame_counter) {
    /* speed 99 = ~59.4 FPS */
    return g_static_frames[fnaf_anim_frame(99.0f, (float)frame_counter / 60.0f, 8, 1)];
}

/* Draw the animated static overlay full-screen at the given alpha. */
static void fnaf_render_draw_static_overlay(fnaf_render *render, float alpha) {
    int handle = fnaf_render_static_frame(render->frame_counter);
    const fnaf_image *img = fnaf_render_texture(render, handle);
    if (!img) return;
    uint32_t a = (uint32_t)(alpha * 255.0f);
    fnaf_color tint = { 255, 255, 255, (uint8_t)a };
    fnaf_gfx_blit(&render->target, img, 0, 0, img->width, img->height,
                  0, 0, tint);
}

/* ------------------------------------------------------------------ */
/* Office scene                                                       */
/* ------------------------------------------------------------------ */

/* Forward declaration: HUD is defined below but used by the office view. */
static void fnaf_render_hud(fnaf_render *render, const fnaf_game *game);

/* Draw the flat office scene (layer 0) into g_scene_buffer. */
static void fnaf_render_office_scene(fnaf_render *render, const fnaf_game *game) {
    const fnaf_door_system *doors = fnaf_game_get_doors(game);
    const fnaf_ai *ai = fnaf_game_get_ai(game);
    const fnaf_animatronic *bonnie = fnaf_ai_get_animatronic(ai, FNAF_ANIM_BONNIE);
    const fnaf_animatronic *chica  = fnaf_ai_get_animatronic(ai, FNAF_ANIM_CHICA);
    int left_closed = fnaf_doors_is_door_closed(doors, FNAF_DOOR_LEFT);
    int right_closed = fnaf_doors_is_door_closed(doors, FNAF_DOOR_RIGHT);
    int left_light = fnaf_doors_is_light_on(doors, FNAF_DOOR_LEFT);
    int right_light = fnaf_doors_is_light_on(doors, FNAF_DOOR_RIGHT);
    int background = FNAF_IMG_OFFICE_BG;

    /* Draw the flat scene into g_scene_buffer. */
    fnaf_image scene_img;
    scene_img.width = 1280;
    scene_img.height = 720;
    scene_img.stride = 1280 * 4u;
    scene_img.pixels = g_scene_buffer;
    scene_img.opaque = 1;

    fnaf_gfx_clear(&scene_img, c_black);

    /* Background panorama (1600x720 drawn into 1280x720 window). */
    {
        const fnaf_image *bg = fnaf_render_texture(render, background);
        if (bg) {
            fnaf_gfx_blit(&scene_img, bg, 0, 0, bg->width, bg->height,
                          (int32_t)-render->pan_x, 0, c_white);
        }
    }

    /* Light changes panorama. */
    if (left_light || right_light) {
        int dark = ((render->frame_counter % 10) == 0);
        if (left_light) {
            int at_door = (bonnie->current_room == FNAF_ROOM_LEFT_DOOR);
            background = dark ? FNAF_IMG_OFFICE_BG
                              : (at_door ? FNAF_IMG_LIGHT_L_BONNIE : FNAF_IMG_LIGHT_L_HALL);
        }
        if (right_light) {
            int at_door = (chica->current_room == FNAF_ROOM_RIGHT_DOOR);
            background = dark ? FNAF_IMG_OFFICE_BG
                              : (at_door ? FNAF_IMG_LIGHT_R_CHICA : FNAF_IMG_LIGHT_R_HALL);
        }
        if (background != FNAF_IMG_OFFICE_BG) {
            const fnaf_image *bg = fnaf_render_texture(render, background);
            if (bg) {
                fnaf_gfx_clear(&scene_img, c_black);
                fnaf_gfx_blit(&scene_img, bg, 0, 0, bg->width, bg->height,
                              (int32_t)-render->pan_x, 0, c_white);
            }
        }
    }

    /* Desk fan (3 blade frames, speed 99 = 59.4 FPS). */
    {
        int fan = fnaf_anim_frame(99.0f, render->time, 3, 1);
        static const int fan_imgs[3] = { FNAF_IMG_FAN_0, FNAF_IMG_FAN_1, FNAF_IMG_FAN_2 };
        const fnaf_image *fan_img = fnaf_render_texture(render, fan_imgs[fan]);
        if (fan_img) {
            fnaf_gfx_blit(&scene_img, fan_img, 0, 0, fan_img->width, fan_img->height,
                          868 - (int32_t)render->pan_x, 400, c_white);
        }
    }

    /* Doors: 16-frame slide tables (position -> frame). */
    {
        float la = fnaf_doors_get_door_amount(doors, FNAF_DOOR_LEFT);
        float ra = fnaf_doors_get_door_amount(doors, FNAF_DOOR_RIGHT);
        int li = (int)(la * 15.0f + 0.5f);
        int ri = (int)(ra * 15.0f + 0.5f);
        if (li < 0) li = 0; if (li > 15) li = 15;
        if (ri < 0) ri = 0; if (ri > 15) ri = 15;
        int lImg = g_door_left_close[li];
        int rImg = g_door_right_close[ri];
        const fnaf_image *li_img = fnaf_render_texture(render, lImg);
        const fnaf_image *ri_img = fnaf_render_texture(render, rImg);
        if (li_img) fnaf_gfx_blit(&scene_img, li_img, 0, 0, li_img->width, li_img->height,
                                  72 - (int32_t)render->pan_x, -1, c_white);
        if (ri_img) fnaf_gfx_blit(&scene_img, ri_img, 0, 0, ri_img->width, ri_img->height,
                                  1270 - (int32_t)render->pan_x, -2, c_white);
    }

    /* Button panels — state table from the event script. */
    {
        int ll = left_light;
        int rl = right_light;
        int lp = left_closed ? (ll ? FNAF_IMG_PANEL_L_CL_LT : FNAF_IMG_PANEL_L_CLOSED)
                            : (ll ? FNAF_IMG_PANEL_L_OP_LT : FNAF_IMG_PANEL_L_OPEN);
        int rp = right_closed ? (rl ? FNAF_IMG_PANEL_R_CL_LT : FNAF_IMG_PANEL_R_CLOSED)
                              : (rl ? FNAF_IMG_PANEL_R_OP_LT : FNAF_IMG_PANEL_R_OPEN);
        const fnaf_image *lpi = fnaf_render_texture(render, lp);
        const fnaf_image *rpi = fnaf_render_texture(render, rp);
        if (lpi) fnaf_gfx_blit(&scene_img, lpi, 0, 0, lpi->width, lpi->height,
                               48 - (int32_t)render->pan_x, 390, c_white);
        if (rpi) fnaf_gfx_blit(&scene_img, rpi, 0, 0, rpi->width, rpi->height,
                               1546 - (int32_t)render->pan_x, 400, c_white);
    }

    /* Golden Freddy slumped in the office. */
    if (render->golden_freddy_in_office) {
        const fnaf_image *gf = fnaf_render_texture(render, FNAF_IMG_GOLDEN_FREDDY);
        if (gf) fnaf_gfx_blit(&scene_img, gf, 0, 0, gf->width, gf->height,
                              660 - (int32_t)render->pan_x, 478, c_white);
    }

    /* Halloween string lights + desk pumpkin. */
    if (game->halloween && !fnaf_cameras_is_monitor_up(fnaf_game_get_cameras(game))) {
        const fnaf_image *lights = fnaf_render_texture(render, FNAF_IMG_OFFICE_LIGHTS);
        if (lights) fnaf_gfx_blit(&scene_img, lights, 0, 0, lights->width, lights->height,
                                  (int32_t)-render->pan_x, -78, c_white);
        static const int pumpkin[7] = { 628, 630, 631, 632, 633, 634, 635 };
        int p = (int)(render->time * 15.0f) % 7;
        const fnaf_image *pi = fnaf_render_texture(render, pumpkin[p]);
        if (pi) fnaf_gfx_blit(&scene_img, pi, 0, 0, pi->width, pi->height,
                              734 - (int32_t)render->pan_x, 485, c_white);
    }
}

/* Draw the office scene with perspective warp + HUD. */
static void fnaf_render_office(fnaf_render *render, const fnaf_game *game) {
    /* Draw the flat scene into g_scene_buffer, then warp into target. */
    {
        uint64_t tsc_start = fnaf_platform_tsc();
        fnaf_render_office_scene(render, game);
        fnaf_timing_record(FNAF_TIMING_COMPOSITE, fnaf_platform_tsc() - tsc_start);
    }

    /* Warp the composed scene through the parabola shader. */
    fnaf_render_perspective(render);

    /* Draw the shared HUD (screen-fixed, drawn flat AFTER the warp). */
    fnaf_render_hud(render, game);

    /* "Open monitor" flip bar — img_420 at instance (554,668), hotspot (299,30). */
    if (!render->raise_active && !render->wipe_active) {
        fnaf_render_draw_instance(render, FNAF_IMG_FLIP_BAR, 554.0f, 668.0f, 0);
    }

    /* Tablet-close dark wipe (obj 73 "flip down 2"). */
    if (render->wipe_active && render->wipe_frame >= 0) {
        fnaf_render_draw_frame(render, g_wipe_seq[render->wipe_frame],
                               0.0f, 0.0f, 1280.0f, 720.0f);
    }
}

/* ------------------------------------------------------------------ */
/* HUD (shared by office and camera)                                  */
/* ------------------------------------------------------------------ */

static void fnaf_render_hud(fnaf_render *render, const fnaf_game *game) {
    const fnaf_power_system *power = &game->power;

    /* MUTE CALL blinks while the phone plays (instance (87,37)). */
    if (render->phone_playing) {
        int on = ((int)(render->time * 2.0f)) % 2 == 0;
        if (on) {
            fnaf_render_draw_instance(render, FNAF_IMG_MUTE_CALL, 87.0f, 37.0f, 0);
        }
    }

    /* Clock — "H AM" on one row: AM img at (1198,31), digits right-aligned
     * at x=1185 with baseline at y=29 (24x30 digits). */
    fnaf_render_draw_instance(render, FNAF_IMG_AM, 1198.0f, 31.0f, 0);
    {
        /* We don't have access to the timer's hour string here; use the
         * game's hour. */
        int hour = fnaf_game_get_hour(game);
        char hs[8];
        fnaf_snprintf(hs, sizeof(hs), "%d", hour);
        float hw = measure_strip_text(&g_strip_hudclock, hs, 1.0f);
        draw_strip_text(render, &g_strip_hudclock, 1185.0f - hw, 29.0f, hs, c_white, 1.0f);
    }

    /* "Night N" — word img_447 at (754,74), digits right-aligned at x=1237
     * with baseline at y=72 (XSMALL 14x17 font). */
    fnaf_render_draw_instance(render, FNAF_IMG_NIGHT_WORD, 754.0f, 74.0f, 0);
    {
        int night = fnaf_game_get_night(game);
        char nb[16];
        fnaf_snprintf(nb, sizeof(nb), "%d", night);
        float nw = measure_strip_text(&g_strip_xsmall, nb, 1.0f);
        draw_strip_text(render, &g_strip_xsmall, 1237.0f - nw, 72.0f, nb, c_white, 1.0f);
    }

    /* Power: "Power left:" img_207 @(106,638) + digits + "%" img_208. */
    fnaf_render_draw_instance(render, FNAF_IMG_POWER_LABEL, 106.0f, 638.0f, 0);
    {
        char num[16];
        /* Original truncates: 999 tenths -> "99" at night start. */
        int p = (int)(fnaf_power_get_power(power));
        fnaf_snprintf(num, sizeof(num), "%d", p);
        float dw = measure_strip_text(&g_strip_hudpower, num, 1.0f);
        draw_strip_text(render, &g_strip_hudpower, 221.0f - dw, 624.0f, num, c_white, 1.0f);
        fnaf_render_draw_frame(render, FNAF_IMG_PERCENT, 224.0f, 632.0f, 11.0f, 14.0f);
    }

    /* Usage: "Usage:" img_189 @(74,674) + usage meter picture. */
    fnaf_render_draw_instance(render, FNAF_IMG_USAGE_LABEL, 74.0f, 674.0f, 0);
    {
        int lvl = fnaf_power_get_usage_level(power);
        if (lvl >= 1 && lvl <= 5) {
            fnaf_render_draw_frame(render, g_usage_meter_img[lvl - 1],
                                   120.0f, 657.0f, 103.0f, 32.0f);
        }
    }
}

/* ------------------------------------------------------------------ */
/* Camera monitor                                                     */
/* ------------------------------------------------------------------ */

/* Camera feed calculation (from etalon CamFeedFor). */
static int fnaf_render_camera_feed(fnaf_render *render, const fnaf_game *game,
                                   fnaf_camera_id camera, int pic_roll, int feed_roll) {
    const fnaf_ai *ai = fnaf_game_get_ai(game);
    const fnaf_animatronic *bonnie = fnaf_ai_get_animatronic(ai, FNAF_ANIM_BONNIE);
    const fnaf_animatronic *chica  = fnaf_ai_get_animatronic(ai, FNAF_ANIM_CHICA);
    const fnaf_animatronic *freddy = fnaf_ai_get_animatronic(ai, FNAF_ANIM_FREDDY);
    int b = (bonnie->current_room == (fnaf_room_id)camera);
    int c = (chica->current_room  == (fnaf_room_id)camera);
    int f = (freddy->current_room == (fnaf_room_id)camera);

    switch (camera) {
    case FNAF_CAM_1A: {
        int bo = (bonnie->current_room == FNAF_ROOM_SHOW_STAGE);
        int ch = (chica->current_room  == FNAF_ROOM_SHOW_STAGE);
        int fr = (freddy->current_room == FNAF_ROOM_SHOW_STAGE);
        if (!bo && !ch && !fr) return CAMFEED_1A_EMPTY;
        if (!bo &&  ch &&  fr) return CAMFEED_1A_NOBC;
        if ( bo &&  ch && !fr) return CAMFEED_1A_NOFC;
        if ( fr && !bo && !ch) return CAMFEED_1A_FREDDY;
        return CAMFEED_1A_FULL;
    }
    case FNAF_CAM_1B:
        if (b) return CAMFEED_1B_BONNIE;
        if (c) return CAMFEED_1B_CHICA;
        return CAMFEED_1B_EMPTY;
    case FNAF_CAM_2A:
        if (b) return CAMFEED_2A_FIGURE;
        return CAMFEED_2A_EMPTY;
    case FNAF_CAM_2B:
        if (b) return CAMFEED_2B_BONNIE;
        if (c) return CAMFEED_2B_CHICA;
        if (pic_roll == 97) return CAMFEED_2B_GOLDEN_POSTER;
        if (pic_roll == 98) return CAMFEED_2B_GOLDEN_POSTER;
        if (pic_roll == 99) return CAMFEED_2B_GOLDEN_POSTER;
        if (pic_roll == 100) return CAMFEED_2B_GOLDEN_POSTER;
        return CAMFEED_2B_EMPTY;
    case FNAF_CAM_3:
        if (b) return CAMFEED_3_BONNIE;
        return CAMFEED_3_EMPTY;
    case FNAF_CAM_4A:
        if (c) return CAMFEED_4A_FIGURE;
        if (f) return CAMFEED_4A_FREDDY;
        if (pic_roll == 100) return CAMFEED_4A_ITSME;
        if (pic_roll == 99) return CAMFEED_4A_EMPTY2;
        return CAMFEED_4A_EMPTY;
    case FNAF_CAM_4B:
        if (f) return CAMFEED_4B_FREDDY;
        if (c) return CAMFEED_4B_CHICA;
        if (pic_roll == 97) return CAMFEED_4B_PAPER1;
        if (pic_roll == 98) return CAMFEED_4B_PAPER2;
        if (pic_roll == 99) return CAMFEED_4B_PAPER3;
        if (pic_roll == 100) return CAMFEED_4B_PAPER4;
        return CAMFEED_4B_EMPTY;
    case FNAF_CAM_5:
        if (b) return CAMFEED_5_BONNIE;
        return CAMFEED_5_EMPTY;
    case FNAF_CAM_7:
        if (c) return CAMFEED_7_VARIANT;
        return CAMFEED_7_EMPTY;
    default:
        return CAMFEED_NONE;
    }
}

/* Camera pan: linear ping-pong over the 320 px slack with end dwells. */
static float fnaf_render_camera_pan(float time) {
    static const int sweep = 320;
    static const int dwell = 100;
    int cycle = sweep * 2 + dwell * 2;
    int c = (int)(time * 60.0f) % cycle;
    float cam_pan = 0.0f;
    if (c < sweep) {
        cam_pan = (float)c;
    } else if (c < sweep + dwell) {
        cam_pan = (float)sweep;
    } else if (c < sweep * 2 + dwell) {
        cam_pan = (float)(sweep * 2 + dwell - c);
    } else {
        cam_pan = 0.0f;
    }
    return cam_pan;
}

/* Render the camera monitor view. */
static void fnaf_render_cameras(fnaf_render *render, const fnaf_game *game,
                                 int monitor_just_came_up) {
    const fnaf_camera_system *cams = fnaf_game_get_cameras(game);
    fnaf_camera_id cam = fnaf_cameras_get_current_camera(cams);
    int feed = CAMFEED_NONE;
    float cam_pan = fnaf_render_camera_pan(render->time);

    /* Tablet raise sequence (plays when monitor first comes up). */
    if (monitor_just_came_up) {
        render->raise_active = 1;
        render->raise_frame = 0;
        render->flash_frame = 0;
    }
    render->previous_monitor = 1;

    if (render->raise_active) {
        /* Office stays visible under the rising tablet. */
        fnaf_render_office(render, game);
        /* Draw raise sequence on top. */
        if (render->raise_frame >= 0 && render->raise_frame < 11) {
            fnaf_render_draw_frame(render, g_raise_seq[render->raise_frame],
                                   0.0f, 0.0f, 1280.0f, 720.0f);
        }
        render->raise_frame++;
        if (render->raise_frame >= 11) {
            render->raise_active = 0;
            render->raise_frame = -1;
        }
        return;
    }

    /* Camera switch flash. */
    if ((int)cam != render->previous_camera) {
        render->flash_active = 1;
        render->flash_frame = 0;
    }
    render->previous_camera = (int)cam;
    if (render->flash_active) {
        /* Advance flash animation */
        /* speed 70 = 42 FPS, 9 frames */
        int flash_frame = fnaf_anim_frame(70.0f, render->time, 9, 0);
        if (flash_frame >= 9) render->flash_active = 0;
        render->flash_frame = flash_frame;
    }

    /* Determine the feed. */
    if (cam == FNAF_CAM_1C) {
        const fnaf_ai *ai = fnaf_game_get_ai(game);
        const fnaf_animatronic *foxy = fnaf_ai_get_animatronic(ai, FNAF_ANIM_FOXY);
        int stage = (int)foxy->foxy_stage;
        if (stage < 0) stage = 0;
        if (stage > 3) stage = 3;
        static const int cove[4] = { COVE_CLOSED, COVE_PEEK, COVE_OUT, COVE_EMPTY };
        if (stage == 3) {
            feed = (render->golden_roll <= 10) ? CAMFEED_1C_ITSME : COVE_EMPTY;
        } else {
            feed = cove[stage];
        }
    } else if (cam >= FNAF_CAM_1A && cam <= FNAF_CAM_7) {
        feed = fnaf_render_camera_feed(render, game, cam, render->golden_roll, render->feed_roll);
        /* Foxy's sprint shows on the CAM 2A feed. */
        if (cam == FNAF_CAM_2A) {
            const fnaf_ai *ai = fnaf_game_get_ai(game);
            const fnaf_animatronic *foxy = fnaf_ai_get_animatronic(ai, FNAF_ANIM_FOXY);
            if (foxy->foxy_running && !foxy->foxy_at_door) {
                int fidx = fnaf_anim_frame(65.0f, (float)foxy->foxy_run_timer / 60.0f, 33, 0);
                feed = g_foxy_run[fidx];
            }
        }
        /* Golden Freddy "LET'S PARTY!" poster on CAM 2B. */
        if (cam == FNAF_CAM_2B && feed == CAMFEED_2B_EMPTY &&
            (render->golden_roll == 1)) {
            feed = CAMFEED_2B_GOLDENFREDDY;
        }
    }

    /* Draw into g_scene_buffer then perspective-warp (same as office). */
    {
        fnaf_image scene_img;
        scene_img.width = 1280;
        scene_img.height = 720;
        scene_img.stride = 1280 * 4u;
        scene_img.pixels = g_scene_buffer;
        scene_img.opaque = 1;

        fnaf_gfx_clear(&scene_img, c_black);

        if (fnaf_game_get_feed_static_ticks(game) > 0) {
            /* Static-out window: blip-flash storm covers the monitor. */
            int bi = g_flash_seq[(int)(render->time * 42.0f) % 9];
            const fnaf_image *bi_img = fnaf_render_texture(render, bi);
            if (bi_img) {
                fnaf_gfx_blit(&scene_img, bi_img, 0, 0,
                              bi_img->width, bi_img->height, 0, 0, c_white);
            }
        } else if (feed >= 0) {
            /* Room feed: 1600x720, warped through perspective like the office. */
            const fnaf_image *feed_img = fnaf_render_texture(render, feed);
            if (feed_img) {
                fnaf_gfx_blit(&scene_img, feed_img, 0, 0,
                              feed_img->width, feed_img->height,
                              (int32_t)-cam_pan, 0, c_white);
            }
        } else if (cam == FNAF_CAM_6) {
            const fnaf_image *ao = fnaf_render_texture(render, FNAF_IMG_AUDIO_ONLY);
            if (ao) {
                int hx, hy;
                fnaf_render_hotspot(FNAF_IMG_AUDIO_ONLY, &hx, &hy);
                fnaf_gfx_blit(&scene_img, ao, 0, 0, ao->width, ao->height,
                              384 - hx, 69 - hy, c_white);
            }
        }
    }

    /* Copy back and warp. */
    fnaf_render_perspective(render);

    /* Layer 2: animated static (monitor only). */
    fnaf_render_draw_static_overlay(render, 0.48f);

    /* Layer 2: blinking red REC light. */
    if (fnaf_anim_frame(2.0f, render->time, 2, 1) == 0) {
        fnaf_render_draw_frame(render, 7, 68.0f, 52.0f, 50.0f, 50.0f);
    }

    /* Layer 2: white flash (camera switch). */
    if (render->flash_active && render->flash_frame >= 0 && render->flash_frame < 9) {
        uint32_t fa = (uint32_t)((50 * 255) / 100); /* 50% brightness default */
        fnaf_color tint = { 255, 255, 255, (uint8_t)fa };
        fnaf_gfx_blit(&render->target,
                      fnaf_render_texture(render, g_flash_seq[render->flash_frame]),
                      0, 0, 1280, 720, 0, 0, tint);
    }

    /* Monitor bezel (img_11 — fully transparent, draws nothing). */
    fnaf_render_draw_instance(render, FNAF_IMG_MONITOR_FRAME, 0.0f, -1.0f, 0);

    /* Location label image. */
    if (cam >= FNAF_CAM_1A && cam <= FNAF_CAM_7) {
        fnaf_render_draw_instance(render, g_cam_labels[cam - FNAF_CAM_1A],
                                  832.0f, 292.0f, 0);
    }

    /* Cam map: 2-frame anim [164, 145] at speed 2 (1.2 FPS). */
    int mf = fnaf_anim_frame(2.0f, render->time, 2, 1);
    fnaf_render_draw_frame(render, mf ? 145 : 164, 848.0f, 313.0f, 400.0f, 400.0f);

    /* Map buttons: gray plates for all, then selected cam's blinking plate. */
    for (int i = 0; i < 11; ++i) {
        fnaf_render_draw_instance(render, FNAF_IMG_CAM_BTN_OFF,
                                  (float)g_cam_map_btn_x[i], (float)g_cam_map_btn_y[i], 0);
    }
    if (cam >= FNAF_CAM_1A && cam <= FNAF_CAM_7) {
        int idx = cam - FNAF_CAM_1A;
        int on = ((int)(render->time * 2.0f)) % 2 == 0;
        fnaf_render_draw_instance(render,
                                  on ? FNAF_IMG_CAM_BTN_ON : FNAF_IMG_CAM_BTN_OFF,
                                  (float)g_cam_map_btn_x[idx], (float)g_cam_map_btn_y[idx], 0);
    }

    /* Camera map labels. */
    for (int i = 0; i < 11; ++i) {
        fnaf_render_draw_instance(render, g_cam_map_labels[i].img,
                                  g_cam_map_labels[i].x, g_cam_map_labels[i].y, 0);
    }

    /* Layer 3: shared HUD. */
    fnaf_render_hud(render, game);

    /* "Put down" bar — img_420 (same flip bar art). */
    fnaf_render_draw_instance(render, FNAF_IMG_FLIP_BAR, 554.0f, 668.0f, 0);
}

/* ------------------------------------------------------------------ */
/* Power out                                                          */
/* ------------------------------------------------------------------ */

static void fnaf_render_power_out(fnaf_render *render, const fnaf_game *game) {
    int po_phase = game->power_out_phase;
    int freddy_face_lit = game->freddy_face_lit;

    int flicker = POWEROUT_DARK;
    if (po_phase == 1) {
        flicker = freddy_face_lit ? POWEROUT_LIT : POWEROUT_DARK;
    }

    /* Draw into g_scene_buffer then perspective-warp. */
    {
        fnaf_image scene_img;
        scene_img.width = 1280;
        scene_img.height = 720;
        scene_img.stride = 1280 * 4u;
        scene_img.pixels = g_scene_buffer;
        scene_img.opaque = 1;

        fnaf_gfx_clear(&scene_img, c_black);

        const fnaf_image *office = fnaf_render_texture(render, POWEROUT_OFFICE);
        if (office) fnaf_gfx_blit(&scene_img, office, 0, 0, office->width, office->height,
                                  0, 0, c_white);
        const fnaf_image *fl = fnaf_render_texture(render, flicker);
        if (fl) fnaf_gfx_blit(&scene_img, fl, 0, 0, fl->width, fl->height,
                              0, 0, c_white);
    }

    fnaf_render_perspective(render);

    /* HUD stays, dimmed. Power reads 0. */
    fnaf_render_draw_instance(render, FNAF_IMG_POWER_LABEL, 106.0f, 638.0f, 0);
    {
        fnaf_color dim = { 154, 154, 154, 255 };
        draw_strip_text(render, &g_strip_hudpower, 221.0f -
                        measure_strip_text(&g_strip_hudpower, "0", 1.0f),
                        624.0f, "0", dim, 1.0f);
        fnaf_render_draw_frame(render, FNAF_IMG_PERCENT, 224.0f, 632.0f, 11.0f, 14.0f);
        /* Re-draw percent with dim color — for simplicity draw it dim too */
        {
            const fnaf_image *pct = fnaf_render_texture(render, FNAF_IMG_PERCENT);
            if (pct) {
                fnaf_gfx_blit(&render->target, pct, 0, 0, pct->width, pct->height,
                              224, 632, dim);
            }
        }
    }
}

/* ------------------------------------------------------------------ */
/* Jump scares                                                        */
/* ------------------------------------------------------------------ */

static void fnaf_render_jumpscare(fnaf_render *render, fnaf_animatronic_id anim,
                                   float elapsed) {
    /* Golden Freddy: full-screen creepy face + twinkles, flat. */
    if (anim == FNAF_ANIM_COUNT) {
        fnaf_render_draw_frame(render, CREEPY_FACE, 0.0f, 0.0f, 1280.0f, 720.0f);
        fnaf_render_draw_frame(render, CREEPY_TWINKLE, 510.0f, 192.0f, 32.0f, 32.0f);
        fnaf_render_draw_frame(render, CREEPY_TWINKLE, 804.0f, 196.0f, 32.0f, 32.0f);
        return;
    }

    /* Power-out kill: dark Freddy face flicker (obj 152). */
    if (anim == FNAF_ANIM_FREDDY_DARK) {
        float f = elapsed * 36.0f;
        int idx;
        if (f < 21.0f) {
            idx = (int)f;
        } else {
            idx = 5 + (int)(f - 21.0f) % 16;
        }
        if (idx < 0) idx = 0;
        if (idx >= 21) idx = 20;
        fnaf_render_draw_frame(render, g_scare_freddy_dark[idx],
                               0.0f, 0.0f, 1280.0f, 720.0f);
        return;
    }

    int frame = 0;
    if (anim == FNAF_ANIM_FREDDY) {
        /* anim 65: 31 frames @ 30 FPS (speed 50), play once, hold last */
        frame = g_scare_freddy[fnaf_anim_frame(50.0f, elapsed, 31, 0)];
    } else if (anim == FNAF_ANIM_FOXY) {
        /* anim 52: 25 frames @ 30 FPS (speed 50), play once, hold last */
        frame = g_scare_foxy[fnaf_anim_frame(50.0f, elapsed, 25, 0)];
    } else if (anim == FNAF_ANIM_BONNIE) {
        /* anim 35: 11 frames @ 45 FPS (speed 75), play once, hold last */
        frame = g_scare_bonnie_kill[fnaf_anim_frame(75.0f, elapsed, 11, 0)];
    } else {
        /* anim 44: 16 frames @ ~60 FPS (speed 99), play once, hold last */
        frame = g_scare_chica_kill[fnaf_anim_frame(99.0f, elapsed, 16, 0)];
    }

    /* Scare frames are 1600x720 room images on layer 0, warped through
     * perspective (drawn at -160 x offset so the face fills the screen). */
    {
        fnaf_image scene_img;
        scene_img.width = 1280;
        scene_img.height = 720;
        scene_img.stride = 1280 * 4u;
        scene_img.pixels = g_scene_buffer;
        scene_img.opaque = 1;

        fnaf_gfx_clear(&scene_img, c_black);

        const fnaf_image *sc = fnaf_render_texture(render, frame);
        if (sc) {
            fnaf_gfx_blit(&scene_img, sc, 0, 0, sc->width, sc->height,
                          -160, 0, c_white);
        }
    }

    fnaf_render_perspective(render);
}

/* ------------------------------------------------------------------ */
/* 6 AM / game over / night complete / intro ad                       */
/* ------------------------------------------------------------------ */

static void fnaf_render_night_complete(fnaf_render *render, const fnaf_game *game,
                                        float elapsed) {
    int night = fnaf_game_get_night(game);

    if (night >= 7) {
        fnaf_render_draw_frame(render, FNAF_IMG_END_NIGHT7, 0.0f, 0.0f,
                               1280.0f, 720.0f);
    } else if (night == 6) {
        fnaf_render_draw_frame(render, FNAF_IMG_END_NIGHT6, 0.0f, 0.0f,
                               1280.0f, 720.0f);
    } else if (night == 5) {
        fnaf_render_draw_frame(render, FNAF_IMG_END_NIGHT5, 0.0f, 0.0f,
                               1280.0f, 720.0f);
    } else {
        /* "Next day" pixel clock: "5" parked at (544,298), "6" slides
         * from y=408 to y=298 over ~1s, "AM" at (640,296). */
        float t = (elapsed < 0.0f) ? 1.0f : (elapsed >= 1.0f ? 1.0f : elapsed);
        float y6 = 408.0f + (298.0f - 408.0f) * t;
        if (t < 1.0f) {
            fnaf_render_draw_instance(render, FNAF_IMG_DIGIT_5, 544.0f, 298.0f, 0);
        }
        fnaf_render_draw_instance(render, FNAF_IMG_AM_BIG, 640.0f, 296.0f, 0);
        fnaf_render_draw_instance(render, FNAF_IMG_DIGIT_6, 548.0f, y6, 0);
    }
}

static void fnaf_render_game_over(fnaf_render *render) {
    fnaf_render_draw_frame(render, FNAF_IMG_GAMEOVER_BG, 0.0f, 0.0f,
                           1280.0f, 720.0f);
    fnaf_render_draw_frame(render, FNAF_IMG_GAMEOVER_TX,
                           (1280.0f - 206.0f) * 0.5f, 300.0f, 206.0f, 27.0f);
}

void fnaf_render_intro_ad(fnaf_render *render) {
    fnaf_render_draw_frame(render, FNAF_IMG_INTRO_AD, 0.0f, 0.0f,
                           1280.0f, 720.0f);
}

/* The colour the screen is cleared with for the given state. */
fnaf_color fnaf_render_clear_color(const fnaf_game *game) {
    (void)game;
    return c_white;
}

/* ------------------------------------------------------------------ */
/* Title menu / disclaimer                                            */
/* ------------------------------------------------------------------ */

void fnaf_render_disclaimer(fnaf_render *render, int blink_on) {
    /* Warning text img_605 at instance (388,242), hotspot (-38,-7). */
    fnaf_render_draw_instance(render, 605, 388.0f, 242.0f, 0);
    if (blink_on) {
        /* "PRESS START" — text not available in freestanding port; skip. */
    }
}

/* ------------------------------------------------------------------ */
/* Title menu — exact port of GameRender::RenderTitle                   */
/* ------------------------------------------------------------------ */

void fnaf_render_title(fnaf_render *render, const fnaf_menu *menu,
                               int has_save, int stars) {
    /* Background with rare lit flickers (1% each: imgs 440/441/442). */
    int bg = FNAF_IMG_MENU_BG;
    unsigned bw = (unsigned)(render->time / 0.08f);
    unsigned bg_roll = (bw * 2654435761u + 0x9E3779B9u) % 100u;
    if (bg_roll == 99) bg = 442;
    else if (bg_roll == 98) bg = 441;
    else if (bg_roll == 97) bg = 440;

    /* Lamp alpha re-rolls every 300 ms */
    unsigned lw = (unsigned)(render->time / 0.3f);
    int lamp_coeff = (int)((lw * 2654435761u + 0x9E3779B9u) % 250u);
    uint32_t lamp_alpha = (uint32_t)(255 - lamp_coeff);
    fnaf_color tint = { 255, 255, 255, (uint8_t)lamp_alpha };
    const fnaf_image *bg_img = fnaf_render_texture(render, bg);
    if (bg_img) {
        fnaf_gfx_blit(&render->target, bg_img, 0, 0, bg_img->width, bg_img->height,
                      0, 0, tint);
    }

    /* Animated static overlay (re-rolls alpha every 90 ms). */
    unsigned sw = (unsigned)(render->time / 0.09f);
    int s_coeff = 50 + (int)((sw * 2654435761u + 0x9E3779B9u) % 100u);
    fnaf_render_draw_static_overlay(render, (255 - s_coeff) / 255.0f);

    /* Blip flash band (title "blip flash 2"). */
    unsigned win = (unsigned)(render->time / 0.3f);
    if ((win * 2654435761u + 0x9E3779B9u) % 3u == 1) {
        static const int band_seq[8] = { 430, 435, 436, 434, 438, 439, 437, 22 };
        int fi = (int)(render->time * 6.0f) % 8;
        unsigned aw = (unsigned)(render->time / 0.08f);
        int coeff = 100 + (int)((aw * 2654435761u + 0x9E3779B9u) % 100u);
        uint32_t a = (uint32_t)((255 - coeff)) << 24;
        fnaf_color btint = { 255, 255, 255, (uint8_t)(a >> 24) };
        fnaf_gfx_blit(&render->target,
                      fnaf_render_texture(render, band_seq[fi]),
                      0, 0, 1280, 720, 0, 0, btint);
    }

    /* Logo + static labels. */
    fnaf_render_draw_instance(render, FNAF_IMG_MENU_LOGO, 172.0f, 68.0f, 0);
    fnaf_render_draw_instance(render, FNAF_IMG_COPYRIGHT, 1044.0f, 686.0f, 0);
    fnaf_render_draw_instance(render, FNAF_IMG_VERSION, 26.0f, 682.0f, 0);

    /* Menu entries. */
    int sel = menu->selection;
    fnaf_render_draw_instance(render, FNAF_IMG_MENU_NEW_GAME, 275.0f, 420.0f, 0);
    if (has_save) fnaf_render_draw_instance(render, FNAF_IMG_MENU_CONTINUE, 275.0f, 492.0f, 0);
    if (menu->unlocked_night >= 6) fnaf_render_draw_instance(render, FNAF_IMG_SIXTH_NIGHT, 285.0f, 571.0f, 0);
    if (menu->unlocked_night >= 7) fnaf_render_draw_instance(render, FNAF_IMG_CUSTOM_NIGHT, 324.0f, 639.0f, 0);

    /* Stars for completed nights. */
    static const float star_x[3] = { 200.0f, 277.0f, 352.0f };
    for (int i = 0; i < stars && i < 3; ++i) {
        fnaf_render_draw_instance(render, FNAF_IMG_MENU_STAR, star_x[i], 338.0f, 0);
    }

    /* "Night" word + selected night number (XSMALL digits). */
    if (has_save) {
        fnaf_render_draw_instance(render, FNAF_IMG_NIGHT_WORD, 174.0f, 512.0f, 0);
        char nb[16];
        fnaf_snprintf(nb, sizeof(nb), "%d", menu->selected_night);
        float nw = measure_strip_text(&g_strip_xsmall, nb, 1.0f);
        draw_strip_text(render, &g_strip_xsmall, 263.0f - nw, 518.0f, nb, c_white, 1.0f);
    }

    /* ">>" cursor beside the active row. */
    float ay = 420.0f;
    if (sel == 1 && has_save) ay = 492.0f;
    else if (sel == 1) ay = 420.0f;
    int blink = ((int)(render->time * 2.0f)) % 2 == 0;
    if (blink && sel != 2) {
        fnaf_render_draw_instance(render, 450, 132.0f, ay, 0);
    }
}

/* ------------------------------------------------------------------ */
/* Night 7 customize screen — exact port of GameRender::RenderCustomize */
/* ------------------------------------------------------------------ */

void fnaf_render_customize(fnaf_render *render,
                                   const int32_t levels[4], int32_t sel) {
    if (!render) return;

    fnaf_render_draw_instance(render, 524, 448.0f, 29.0f, 0);   // "Custom Night" heading
    fnaf_render_draw_instance(render, 527, 118.0f, 187.0f, 0);  // Freddy panel
    fnaf_render_draw_instance(render, 528, 403.0f, 187.0f, 0);  // Bonnie panel
    fnaf_render_draw_instance(render, 529, 682.0f, 187.0f, 0);  // Chica panel
    fnaf_render_draw_instance(render, 536, 957.0f, 187.0f, 0);  // Foxy panel
    fnaf_render_draw_instance(render, 537, 118.0f, 425.0f, 0);  // name plates
    fnaf_render_draw_instance(render, 537, 402.0f, 425.0f, 0);
    fnaf_render_draw_instance(render, 537, 684.0f, 425.0f, 0);
    fnaf_render_draw_instance(render, 537, 960.0f, 425.0f, 0);
    fnaf_render_draw_instance(render, 531, 140.0f, 108.0f, 0);  // captions
    fnaf_render_draw_instance(render, 535, 425.0f, 108.0f, 0);
    fnaf_render_draw_instance(render, 533, 714.0f, 108.0f, 0);
    fnaf_render_draw_instance(render, 534, 1004.0f, 108.0f, 0);
    fnaf_render_draw_instance(render, 593, 116.0f, 654.0f, 0);  // hint strip
    fnaf_render_draw_instance(render, 530, 1044.0f, 603.0f, 0); // START

    static const float rx[4] = { 311.0f, 593.0f, 876.0f, 1154.0f };
    static const float lx[4] = { 122.0f, 406.0f, 690.0f, 969.0f };
    for (int32_t i = 0; i < 4; ++i) {
        fnaf_render_draw_instance(render, 541, rx[i], 470.0f, 0);   // "+" arrows
        fnaf_render_draw_instance(render, 542, lx[i], 470.0f, 0);   // "-" arrows
    }

    static const float nx[4] = { 267, 550, 832, 1112 };
    char nb[8];
    for (int32_t i = 0; i < 4; ++i) {
        fnaf_snprintf(nb, sizeof(nb), "%d", levels[i]);
        draw_strip_text(render, &g_strip_night, nx[i], 532, nb, c_white, 1.0f);
    }

    if (sel >= 0 && sel < 4) {
        static const float cx[4] = { 104, 389, 668, 943 };
        fnaf_render_fill_rect(render, cx[sel], 180.0f, 254.0f, 6.0f,
                              (fnaf_color){0x30, 0xFF, 0xFF, 0xFF});
        fnaf_render_fill_rect(render, cx[sel], 620.0f, 254.0f, 6.0f,
                              (fnaf_color){0x30, 0xFF, 0xFF, 0xFF});
        fnaf_render_fill_rect(render, cx[sel], 180.0f, 6.0f, 446.0f,
                              (fnaf_color){0x30, 0xFF, 0xFF, 0xFF});
        fnaf_render_fill_rect(render, cx[sel] + 248.0f, 180.0f, 6.0f, 446.0f,
                              (fnaf_color){0x30, 0xFF, 0xFF, 0xFF});
    }
}

void fnaf_render_init(fnaf_render *render, fnaf_texture_cache *textures) {
    fnaf_memset(render, 0, sizeof(*render));
    render->textures = textures;
    render->previous_camera = -1;
    render->golden_roll = 1;
    render->feed_roll = 1;
    render->previous_monitor = 0;
    render->wipe_frame = -1;
    render->pan_x = 0.0f;
    render->golden_poster_armed = 0;
    render->cam_flash_percent = 50;
    render->cam_highlight = -1;
    render->feed_t = 0.0f;
    render->last_time = 0.0f;

    fnaf_render_perspective_init();
}

void fnaf_render_frame(fnaf_render *render, const fnaf_game *game) {
    const fnaf_camera_system *cams = fnaf_game_get_cameras(game);
    fnaf_game_state state = fnaf_game_get_state(game);
    int monitor_up = fnaf_cameras_is_monitor_up(cams);
    int was_monitor_up = render->previous_monitor;

    render->frame_counter++;

    /* Update camera feed roll every 1 second (reference: alterable[5]). */
    render->feed_t += render->time - render->last_time;
    render->last_time = render->time;
    if (render->feed_t >= 1.0f) {
        render->feed_t -= 1.0f;
        render->feed_roll = 1 + (int)(render->frame_counter % 30);
    }

    /* Office effect state machine — uses the OLD previous_monitor value
     * so edge detection works correctly. previous_monitor is updated at
     * the end of this function, after the state-specific renderers have
     * had a chance to see the transition. */
    if (was_monitor_up && !monitor_up) {
        render->wipe_active = 1;
        render->wipe_frame = 0;
        render->raise_active = 0;
        render->previous_camera = -1;
        /* Roll "random for pic" = Random(100)+1 when monitor drops. */
        render->golden_roll = 1 + (int)(render->frame_counter % 100);
    }

    if (render->wipe_active) {
        render->wipe_frame++;
        if (render->wipe_frame >= 11) {
            render->wipe_active = 0;
            render->wipe_frame = -1;
        }
    }

    fnaf_gfx_clear(&render->target, c_white);

    switch (state) {
    case FNAF_STATE_MENU:
        fnaf_render_draw_frame(render, FNAF_IMG_MENU_BG, 0.0f, 0.0f,
                               1280.0f, 720.0f);
        break;
    case FNAF_STATE_DISCLAIMER:
        fnaf_render_disclaimer(render, ((int)(render->time * 2.0f)) % 2 == 0);
        break;

    case FNAF_STATE_INTRO_AD:
        fnaf_render_intro_ad(render);
        break;

    case FNAF_STATE_NIGHT_START: {
        int night = fnaf_game_get_night(game);
        if (night < 1) night = 1;
        if (night > 7) night = 7;
        /* White-noise flash background (blip cycle, ~12 FPS). */
        int bf = g_blip_frames[(int)(render->time * 12.0f) % 9];
        fnaf_render_draw_frame(render, bf, 0.0f, 0.0f, 1280.0f, 720.0f);
        /* The card itself at instance (646,318). */
        fnaf_render_draw_instance(render, g_night_cards[night], 646.0f, 318.0f, 0);
        break;
    }

    case FNAF_STATE_PLAYING:
        if (monitor_up) {
            fnaf_render_cameras(render, game, was_monitor_up);
        } else {
            fnaf_render_office(render, game);
        }
        break;

    case FNAF_STATE_POWER_OUT:
        fnaf_render_power_out(render, game);
        break;

    case FNAF_STATE_NIGHT_COMPLETE: {
        float elapsed = (float)fnaf_timer_get_remaining_seconds(fnaf_game_get_timer(game));
        fnaf_render_night_complete(render, game, elapsed);
        break;
    }

    case FNAF_STATE_GAME_OVER:
        fnaf_render_game_over(render);
        break;

    case FNAF_STATE_JUMPSCARE: {
        fnaf_animatronic_id anim = fnaf_game_get_jumpscare_animatronic(game);
        float elapsed = fnaf_game_get_jumpscare_duration_sec(game);
        fnaf_render_jumpscare(render, anim, elapsed);
        break;
    }

    default:
        break;
    }

    render->previous_monitor = monitor_up;
}

void fnaf_render_play_jumpscare_sound(fnaf_animatronic_id anim) {
    /* Sound handled in the audio system. */
    (void)anim;
}
