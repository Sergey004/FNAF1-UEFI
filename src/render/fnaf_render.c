/*
 * fnaf_render.c - the renderer.
 *
 * This is the port of the reference project's GameRender.cpp. The layer
 * order, the asset handles, the positions and the animations are taken from
 * there.
 *
 * Two things are deliberately left out:
 *
 *   - the text. The reference draws its text from a font atlas, and the
 *     atlas is an asset of the original game, so it does not belong in this
 *     repository. Everything that was a word is simply not drawn.
 *   - the perspective shader. The original warps the office through a
 *     parabola shader; the port does the same warp per column, which is
 *     what the shader does.
 */
#include "include/fnaf_render.h"

#include "../core/include/fnaf_rooms.h"
#include "include/fnaf_assets.h"
#include "include/fnaf_hotspots.h"

#include <stddef.h>
#include "../core/include/fnaf_libc.h"

/* The doors, as the 16 frame slide of the reference. */
static const int g_door_left_close[16] = {
    103, 88, 105, 89, 91, 92, 93, 94, 95, 96, 97, 98, 99, 100, 101, 102
};
static const int g_door_right_close[16] = {
    119, 104, 121, 106, 107, 108, 109, 110, 111, 112, 113, 114, 115, 116, 117, 118
};

/* The dark wipe that plays when the tablet is put down. */
static const int g_wipe_sequence[11] = {
    141, 140, 139, 138, 137, 136, 133, 132, 144, 46, 142
};

/* The camera feeds, as the reference's PakCamFeed enum. */
#define CAMFEED_NONE          (-1)
#define CAMFEED_1A_FULL       19
#define CAMFEED_1A_NOBC       68
#define CAMFEED_1A_NOFC       223
#define CAMFEED_1A_FREDDY     224
#define CAMFEED_1A_EMPTY      484
#define CAMFEED_1B_EMPTY      48
#define CAMFEED_1B_BONNIE     90
#define CAMFEED_1B_CHICA      215
#define COVE_CLOSED           66
#define COVE_PEEK             211
#define COVE_OUT              338
#define COVE_EMPTY            240
#define CAMFEED_2A_EMPTY      43
#define CAMFEED_2A_FIGURE     206
#define CAMFEED_2B_EMPTY      0
#define CAMFEED_2B_BONNIE     479
#define CAMFEED_3_EMPTY       62
#define CAMFEED_3_BONNIE      190
#define CAMFEED_4A_EMPTY      67
#define CAMFEED_4A_EMPTY2     546
#define CAMFEED_4A_ITSME      554
#define CAMFEED_4A_FIGURE     221
#define CAMFEED_4A_FREDDY     487
#define CAMFEED_4B_EMPTY      121
#define CAMFEED_4B_FREDDY     486
#define CAMFEED_4B_FIGURE     220
#define CAMFEED_5_EMPTY       540
#define CAMFEED_6_NONE        CAMFEED_NONE
#define CAMFEED_7_EMPTY       544

/* The usage meters, one picture per level. */
static const int g_usage_meter[5] = { 212, 213, 214, 456, 455 };

/* The camera location labels. */
static const int g_camera_labels[11] = {
    FNAF_IMG_LOC_SHOWSTAGE, FNAF_IMG_LOC_DINING, FNAF_IMG_LOC_COVE,
    FNAF_IMG_LOC_WESTHALL, FNAF_IMG_LOC_WHALL_COR, FNAF_IMG_LOC_CLOSET,
    FNAF_IMG_LOC_EASTHALL, FNAF_IMG_LOC_EHALL_COR, FNAF_IMG_LOC_BACKSTAGE,
    FNAF_IMG_LOC_KITCHEN, FNAF_IMG_LOC_RESTROOMS
};

/* The camera pan: a linear ping-pong over the 320 pixels of slack. */
#define CAM_PAN_RANGE 320
#define CAM_PAN_SWEEP 320
#define CAM_PAN_DWELL 100

/* The perspective of the office, from the reference. */
#define PERSP_ZOOM      300.0f
#define PERSP_CENTER_Y  355.0f
#define PERSP_CURVE       4.0f

/* The serialized perspective object of FNAF 1: 1324x754 over the 1280x720
 * window, with the origin at (-22,-22). */
#define FNAF_PERSP_OBJ_W 1324
#define FNAF_PERSP_OBJ_H  754
#define FNAF_PERSP_ORG_X  -22
#define FNAF_PERSP_ORG_Y  -22
#define FNAF_PERSP_WIN_W 1280
#define FNAF_PERSP_WIN_H  720

/* ------------------------------------------------------------------ */

static fnaf_color fnaf_color_rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    fnaf_color color;

    color.r = r;
    color.g = g;
    color.b = b;
    color.a = a;
    return color;
}

static const fnaf_color fnaf_color_white = { 255u, 255u, 255u, 255u };

void fnaf_render_init(fnaf_render *render, fnaf_texture_cache *textures) {
    fnaf_memset(render, 0, sizeof(*render));
    render->textures = textures;
    render->previous_camera = -1;
    render->golden_roll = 1;
    render->feed_roll = 1;
    render->previous_monitor = 0;
    render->wipe_frame = -1;
}

/* ------------------------------------------------------------------ */

/*
 * The frame of an animation: the reference's CfAnimFrame.
 *
 * `count` frames, `fps` frames per second, looping or holding the last
 * frame.
 */
static int fnaf_anim_frame(float time, int fps, int count, int loop) {
    int frame;

    if (count <= 0) {
        return 0;
    }
    frame = (int)(time * (float)fps);
    if (loop) {
        return frame % count;
    }
    if (frame >= count) {
        frame = count - 1;
    }
    if (frame < 0) {
        frame = 0;
    }
    return frame;
}

/* Draw a texture by its handle. */
static void fnaf_render_draw_handle_to(fnaf_image *target, fnaf_render *render,
                                       int handle, int32_t x, int32_t y,
                                       uint32_t width, uint32_t height) {
    char name[24];
    const fnaf_image *image;

    if (handle < 0) {
        return;
    }
    fnaf_snprintf(name, sizeof(name), "img_%d", handle);
    image = fnaf_textures_get(render->textures, name);
    if (image == NULL) {
        return;
    }

    if ((width == image->width) && (height == image->height)) {
        fnaf_gfx_blit(target, image, 0, 0, width, height, x, y, fnaf_color_white);
    } else {
        fnaf_gfx_blit_scaled(target, image, 0, 0, image->width, image->height,
                              x, y, width, height, fnaf_color_white);
    }
}

static void fnaf_render_draw_handle(fnaf_render *render, int handle,
                                     int32_t x, int32_t y,
                                     uint32_t width, uint32_t height) {
    fnaf_render_draw_handle_to(&render->target, render, handle, x, y, width, height);
}

/* Draw a texture by its handle at its own size. */
static void fnaf_render_draw_to(fnaf_image *target, fnaf_render *render,
                                int handle, int32_t x, int32_t y) {
    char name[24];
    const fnaf_image *image;

    if (handle < 0) {
        return;
    }
    fnaf_snprintf(name, sizeof(name), "img_%d", handle);
    image = fnaf_textures_get(render->textures, name);
    if (image == NULL) {
        return;
    }
    fnaf_gfx_blit(target, image, 0, 0, image->width, image->height,
                  x, y, fnaf_color_white);
}

static void fnaf_render_draw(fnaf_render *render, int handle, int32_t x, int32_t y) {
    fnaf_render_draw_to(&render->target, render, handle, x, y);
}

/* ------------------------------------------------------------------ */
/* The perspective                                                     */
/* ------------------------------------------------------------------ */

/*
 * The office is warped through a parabola, the way the original's
 * Perspective extension does it. The reference's shader:
 *
 *     fB    = 1 - zoom / objH
 *     fC(u) = max(0.02, 1 + (fB - 1) * curve * (u - 0.5)^2)
 *     src.y = (v - pivot) * fC + pivot
 *
 * The serialized object of FNAF 1 is 1324x754 over the 1280x720 window
 * with the origin at (-22,-22), so the visible window samples the
 * parabola over u in [22/1324, 1302/1324]. At the edges fC is about 0.63,
 * so the edge columns stretch the source band and the office appears to
 * bulge.
 *
 * The source is the captured scene, so the horizontal coordinate is the
 * one the shader uses: the window samples the central part of the capture
 * and stretches it to the full width.
 */
static void fnaf_render_perspective(fnaf_render *render, const fnaf_image *source,
                                    uint32_t object_height) {
    uint32_t x;
    uint32_t y;
    float    f_b;
    float    pivot;
    float    u0 = (float)FNAF_PERSP_ORG_X / (float)FNAF_PERSP_OBJ_W;
    float    u1 = (float)(FNAF_PERSP_WIN_W - FNAF_PERSP_ORG_X) / (float)FNAF_PERSP_OBJ_W;
    float    v0 = (float)FNAF_PERSP_ORG_Y / (float)FNAF_PERSP_OBJ_H;
    float    v1 = (float)(FNAF_PERSP_WIN_H - FNAF_PERSP_ORG_Y) / (float)FNAF_PERSP_OBJ_H;
    float    u_span = u1 - u0;
    float    v_span = v1 - v0;

    if (object_height == 0u) {
        return;
    }

    f_b = 1.0f - PERSP_ZOOM / (float)FNAF_PERSP_OBJ_H;
    pivot = (PERSP_CENTER_Y - (float)FNAF_PERSP_ORG_Y) / (float)FNAF_PERSP_OBJ_H;

    for (y = 0u; y < render->target.height; y++) {
        float v = v0 + ((float)y + 0.5f) / (float)render->target.height * v_span;

        for (x = 0u; x < render->target.width; x++) {
            float   u = u0 + ((float)x + 0.5f) / (float)render->target.width * u_span;
            float   f_c = 1.0f + (f_b - 1.0f) * PERSP_CURVE * (u - 0.5f) * (u - 0.5f);
            float   source_y = (v - pivot) * f_c + pivot;
            float   capture_x = u * (float)source->width;
            float   capture_y = source_y * (float)source->height;
            int32_t x0 = (int32_t)capture_x;
            int32_t y0 = (int32_t)capture_y;
            float   fx = capture_x - (float)x0;
            float   fy = capture_y - (float)y0;
            uint8_t *target;

            if (f_c < 0.02f) {
                f_c = 0.02f;
            }
            if ((x0 < 0) || (y0 < 0) ||
                (x0 >= (int32_t)source->width) || (y0 >= (int32_t)source->height)) {
                continue;
            }

            target = render->target.pixels +
                (size_t)y * render->target.stride + (size_t)x * 4u;

            /* The shader samples with linear filtering. */
            {
                int      c;
                uint32_t x1 = (uint32_t)x0 + 1u;
                uint32_t y1 = (uint32_t)y0 + 1u;
                uint32_t sx1 = (x1 < source->width) ? x1 : (uint32_t)x0;
                uint32_t sy1 = (y1 < source->height) ? y1 : (uint32_t)y0;

                for (c = 0; c < 3; c++) {
                    float top = (float)source->pixels[
                        (size_t)y0 * source->stride + (size_t)x0 * 4u + c] * (1.0f - fx) +
                        (float)source->pixels[
                        (size_t)y0 * source->stride + (size_t)sx1 * 4u + c] * fx;
                    float bottom = (float)source->pixels[
                        (size_t)sy1 * source->stride + (size_t)x0 * 4u + c] * (1.0f - fx) +
                        (float)source->pixels[
                        (size_t)sy1 * source->stride + (size_t)sx1 * 4u + c] * fx;
                    float value = top * (1.0f - fy) + bottom * fy;

                    if (value < 0.0f) {
                        value = 0.0f;
                    }
                    if (value > 255.0f) {
                        value = 255.0f;
                    }
                    target[c] = (uint8_t)value;
                }
                target[3] = 255u;
            }
        }
    }
}

/* ------------------------------------------------------------------ */
/* The HUD                                                             */
/* ------------------------------------------------------------------ */

/*
 * The HUD of the reference: the clock, the night number, the power and the
 * usage. The digits of the reference are drawn with font strips, and the
 * font is an asset of the original game, so only the picture parts are
 * drawn here.
 */
static void fnaf_render_hud(fnaf_render *render, const fnaf_game *game) {
    const fnaf_game_timer *timer = fnaf_game_get_timer(game);

    /* The clock. */
    fnaf_render_draw(render, FNAF_IMG_AM, 1198, 31);

    /* The night number, while the phone call plays. */
    if (render->phone_playing) {
        fnaf_render_draw(render, FNAF_IMG_NIGHT_WORD, 754, 74);
    }

    /* The power. */
    fnaf_render_draw(render, FNAF_IMG_POWER_LABEL, 106, 638);
    fnaf_render_draw(render, FNAF_IMG_PERCENT, 224, 632);

    /* The usage meter. */
    {
        const fnaf_door_system *doors = fnaf_game_get_doors(game);
        int level = 1;

        if (fnaf_cameras_is_monitor_up(fnaf_game_get_cameras(game))) {
            level++;
        }
        if (fnaf_doors_is_door_settled_closed(doors, FNAF_DOOR_LEFT)) {
            level++;
        }
        if (fnaf_doors_is_door_settled_closed(doors, FNAF_DOOR_RIGHT)) {
            level++;
        }
        if (fnaf_doors_is_light_on(doors, FNAF_DOOR_LEFT)) {
            level++;
        }
        if (fnaf_doors_is_light_on(doors, FNAF_DOOR_RIGHT)) {
            level++;
        }
        if ((level >= 1) && (level <= 5)) {
            fnaf_render_draw_handle(render, g_usage_meter[level - 1], 120, 657,
                                    103, 32);
        }
    }

    /* The mute button blinks while the phone call plays. */
    if (render->phone_playing) {
        int on = ((int)(render->time * 2.0f) % 2) == 0;

        if (on) {
            fnaf_render_draw(render, FNAF_IMG_MUTE_CALL, 87, 37);
        }
    }

    (void)timer;
}

/* ------------------------------------------------------------------ */
/* The office                                                          */
/* ------------------------------------------------------------------ */

static void fnaf_render_office(fnaf_render *render, const fnaf_game *game) {
    const fnaf_door_system *doors = fnaf_game_get_doors(game);
    const fnaf_ai *ai = fnaf_game_get_ai(game);
    const fnaf_animatronic *bonnie = fnaf_ai_get_animatronic(ai, FNAF_ANIM_BONNIE);
    const fnaf_animatronic *chica = fnaf_ai_get_animatronic(ai, FNAF_ANIM_CHICA);
    int left_closed = fnaf_doors_is_door_closed(doors, FNAF_DOOR_LEFT);
    int right_closed = fnaf_doors_is_door_closed(doors, FNAF_DOOR_RIGHT);
    int left_light = fnaf_doors_is_light_on(doors, FNAF_DOOR_LEFT);
    int right_light = fnaf_doors_is_light_on(doors, FNAF_DOOR_RIGHT);
    int background = FNAF_IMG_OFFICE_BG;
    int left_panel;
    int right_panel;
    int left_image;
    int right_image;
    int fan;

    /* The door and light panels. */
    left_panel = left_closed ? (left_light ? FNAF_IMG_PANEL_L_CL_LT : FNAF_IMG_PANEL_L_CLOSED)
                             : (left_light ? FNAF_IMG_PANEL_L_OP_LT : FNAF_IMG_PANEL_L_OPEN);
    right_panel = right_closed ? (right_light ? FNAF_IMG_PANEL_R_CL_LT : FNAF_IMG_PANEL_R_CLOSED)
                              : (right_light ? FNAF_IMG_PANEL_R_OP_LT : FNAF_IMG_PANEL_R_OPEN);

    /*
     * The light changes the panorama: the lit hall, or the animatronic
     * standing in the doorway. The fluorescent lamp flickers, so every
     * tenth frame is dark.
     */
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
    }

    /* The doors slide in 16 frames. */
    {
        float la = fnaf_doors_get_door_amount(doors, FNAF_DOOR_LEFT);
        float ra = fnaf_doors_get_door_amount(doors, FNAF_DOOR_RIGHT);
        int   li = (int)(la * 15.0f + 0.5f);
        int   ri = (int)(ra * 15.0f + 0.5f);

        if (li < 0) {
            li = 0;
        }
        if (li > 15) {
            li = 15;
        }
        if (ri < 0) {
            ri = 0;
        }
        if (ri > 15) {
            ri = 15;
        }
        left_image = g_door_left_close[li];
        right_image = g_door_right_close[ri];
    }

    /* The desk fan turns at 59.4 frames per second. */
    fan = fnaf_anim_frame(render->time, 59, 3, 1);
    switch (fan) {
    case 0:  fan = FNAF_IMG_FAN_0; break;
    case 1:  fan = FNAF_IMG_FAN_1; break;
    default: fan = FNAF_IMG_FAN_2; break;
    }

    /*
     * The scene is composed into a buffer of its own and then warped
     * through the parabola, the way the original does it.
     */
    {
        fnaf_image scene;
        uint8_t  *pixels;

        /* The capture is the 1280x720 window; the panorama is wider and
         * the layers shift inside it. */
        pixels = (uint8_t *)fnaf_platform_alloc(
            (size_t)FNAF_SCREEN_WIDTH * FNAF_FRAME_HEIGHT * 4u);
        if (pixels == NULL) {
            return;
        }

        scene.width = FNAF_SCREEN_WIDTH;
        scene.height = FNAF_FRAME_HEIGHT;
        scene.stride = FNAF_SCREEN_WIDTH * 4u;
        scene.pixels = pixels;
        scene.opaque = 1;

        /*
         * The scene layers shift with the pan, the way the reference draws
         * them: the panorama is 1600 pixels wide and the window is 1280.
         */
        {
            int32_t pan = (int32_t)render->pan_x;

            fnaf_gfx_clear(&scene, fnaf_color_rgba(0u, 0u, 0u, 255u));
            fnaf_render_draw_handle_to(&scene, render, background, -pan, 0,
                                       FNAF_OFFICE_WIDTH, FNAF_FRAME_HEIGHT);
            fnaf_render_draw_to(&scene, render, fan, 868 - pan, 400);
            fnaf_render_draw_to(&scene, render, left_image, 72 - pan, -1);
            fnaf_render_draw_to(&scene, render, right_image, 1270 - pan, -2);
            fnaf_render_draw_to(&scene, render, left_panel, 48 - pan, 390);
            fnaf_render_draw_to(&scene, render, right_panel, 1546 - pan, 400);

            /* Golden Freddy, slumped in the office. */
            if (render->golden_freddy_in_office) {
                fnaf_render_draw_to(&scene, render, FNAF_IMG_GOLDEN_FREDDY, 660 - pan, 478);
            }
        }

        /*
         * The office is a 1600 pixel panorama seen through a 1280 pixel
         * window, which the player pans with the mouse.
         */
        fnaf_render_perspective(render, &scene, FNAF_FRAME_HEIGHT);

        fnaf_platform_free(pixels);
    }

    fnaf_render_hud(render, game);

    /* The strip that raises the tablet. */
    if (!render->raise_active && !render->wipe_active) {
        fnaf_render_draw(render, FNAF_IMG_FLIP_BAR, 554, 668);
    }

    /* The dark wipe that plays when the tablet is put down. */
    if (render->wipe_active && (render->wipe_frame >= 0)) {
        fnaf_render_draw_handle(render, g_wipe_sequence[render->wipe_frame],
                                0, 0, FNAF_FRAME_WIDTH, FNAF_FRAME_HEIGHT);
    }
}

/* ------------------------------------------------------------------ */
/* The cameras                                                         */
/* ------------------------------------------------------------------ */

/*
 * The feed of a camera: the picture of a room depends on who is standing
 * in it.
 */
static int fnaf_render_camera_feed(const fnaf_game *game, fnaf_camera_id camera,
                                   int pic_roll) {
    const fnaf_ai *ai = fnaf_game_get_ai(game);
    const fnaf_animatronic *bonnie = fnaf_ai_get_animatronic(ai, FNAF_ANIM_BONNIE);
    const fnaf_animatronic *chica = fnaf_ai_get_animatronic(ai, FNAF_ANIM_CHICA);
    const fnaf_animatronic *freddy = fnaf_ai_get_animatronic(ai, FNAF_ANIM_FREDDY);
    int b = (bonnie->current_room == (fnaf_room_id)camera);
    int c = (chica->current_room == (fnaf_room_id)camera);
    int f = (freddy->current_room == (fnaf_room_id)camera);

    switch (camera) {
    case FNAF_CAM_1A: {
        int bo = (bonnie->current_room == FNAF_ROOM_SHOW_STAGE);
        int ch = (chica->current_room == FNAF_ROOM_SHOW_STAGE);
        int fr = (freddy->current_room == FNAF_ROOM_SHOW_STAGE);

        if (!bo && !ch && !fr) {
            return CAMFEED_1A_EMPTY;
        }
        if (!bo && ch && fr) {
            return CAMFEED_1A_NOBC;
        }
        if (bo && ch && !fr) {
            return CAMFEED_1A_NOFC;
        }
        if (fr && !bo && !ch) {
            return CAMFEED_1A_FREDDY;
        }
        return CAMFEED_1A_FULL;
    }

    case FNAF_CAM_1B:
        if (b) {
            return CAMFEED_1B_BONNIE;
        }
        if (c) {
            return CAMFEED_1B_CHICA;
        }
        return CAMFEED_1B_EMPTY;

    case FNAF_CAM_2A:
        if (b) {
            return CAMFEED_2A_FIGURE;
        }
        return CAMFEED_2A_EMPTY;

    case FNAF_CAM_2B:
        if (b) {
            return CAMFEED_2B_BONNIE;
        }
        return CAMFEED_2B_EMPTY;

    case FNAF_CAM_3:
        if (b) {
            return CAMFEED_3_BONNIE;
        }
        return CAMFEED_3_EMPTY;

    case FNAF_CAM_4A:
        if (c) {
            return CAMFEED_4A_FIGURE;
        }
        if (f) {
            return CAMFEED_4A_FREDDY;
        }
        if (pic_roll == 100) {
            return CAMFEED_4A_ITSME;
        }
        if (pic_roll == 99) {
            return CAMFEED_4A_EMPTY2;
        }
        return CAMFEED_4A_EMPTY;

    case FNAF_CAM_4B:
        if (f) {
            return CAMFEED_4B_FREDDY;
        }
        if (c) {
            return CAMFEED_4B_FIGURE;
        }
        return CAMFEED_4B_EMPTY;

    case FNAF_CAM_5:
        return CAMFEED_5_EMPTY;

    case FNAF_CAM_6:
        return CAMFEED_6_NONE;

    case FNAF_CAM_7:
        return CAMFEED_7_EMPTY;

    default:
        return CAMFEED_NONE;
    }
}

static void fnaf_render_cameras(fnaf_render *render, const fnaf_game *game) {
    const fnaf_camera_system *cameras = fnaf_game_get_cameras(game);
    fnaf_camera_id camera = fnaf_cameras_get_current_camera(cameras);
    int feed;
    int32_t pan;

    /* The feed drifts slowly from side to side, the way the original does. */
    {
        int32_t c = (int32_t)(render->time * 60.0f) %
                    (CAM_PAN_SWEEP * 2 + CAM_PAN_DWELL * 2);

        if (c < CAM_PAN_SWEEP) {
            pan = c;
        } else if (c < CAM_PAN_SWEEP + CAM_PAN_DWELL) {
            pan = CAM_PAN_SWEEP;
        } else if (c < CAM_PAN_SWEEP * 2 + CAM_PAN_DWELL) {
            pan = CAM_PAN_SWEEP * 2 + CAM_PAN_DWELL - c;
        } else {
            pan = 0;
        }
    }

    /* The feed of the room. */
    if (camera == FNAF_CAM_1C) {
        const fnaf_ai *ai = fnaf_game_get_ai(game);
        const fnaf_animatronic *foxy = fnaf_ai_get_animatronic(ai, FNAF_ANIM_FOXY);
        int stage = (int)foxy->foxy_stage;

        if (stage < 0) {
            stage = 0;
        }
        if (stage > 3) {
            stage = 3;
        }
        switch (stage) {
        case 0:  feed = COVE_CLOSED; break;
        case 1:  feed = COVE_PEEK; break;
        case 2:  feed = COVE_OUT; break;
        default: feed = COVE_EMPTY; break;
        }
    } else {
        feed = fnaf_render_camera_feed(game, camera, render->golden_roll);
    }

    if (fnaf_game_get_feed_static_ticks(game) > 0) {
        /* The feed is hidden while the static runs. */
        fnaf_render_draw_handle(render, FNAF_IMG_CAM_STATIC, 0, 0,
                                FNAF_FRAME_WIDTH, FNAF_FRAME_HEIGHT);
    } else if (feed >= 0) {
        /* The room picture is 1600 pixels wide and drifts inside it. */
        fnaf_render_draw_handle(render, feed, pan, 0, FNAF_OFFICE_WIDTH,
                                FNAF_FRAME_HEIGHT);
    }

    /* The kitchen has no picture, only the notice. */
    if (camera == FNAF_CAM_6) {
        fnaf_render_draw(render, FNAF_IMG_AUDIO_ONLY, 384, 69);
    }

    /* The name of the room. */
    if ((camera >= FNAF_CAM_1A) && (camera <= FNAF_CAM_7)) {
        fnaf_render_draw(render, g_camera_labels[camera], 832, 292);
    }

    /* The map of the building. */
    fnaf_render_draw(render, FNAF_IMG_CAM_MAP, 848, 313);

    /* The blinking button of the selected camera. */
    {
        int blink = ((render->frame_counter / 15) % 2) == 0;

        fnaf_render_draw(render, blink ? FNAF_IMG_CAM_BTN_ON : FNAF_IMG_CAM_BTN_OFF,
                         880, 340);
    }

    fnaf_render_hud(render, game);

    /* The strip that lowers the tablet. */
    fnaf_render_draw(render, FNAF_IMG_CAM_FLIP_BAR, 589, 599);
}

/* ------------------------------------------------------------------ */
/* The screens                                                         */
/* ------------------------------------------------------------------ */

static void fnaf_render_menu(fnaf_render *render) {
    fnaf_render_draw_handle(render, FNAF_IMG_MENU_BG, 0, 0,
                            FNAF_FRAME_WIDTH, FNAF_FRAME_HEIGHT);
}

static void fnaf_render_night_card(fnaf_render *render, int night) {
    static const int cards[7] = {
        FNAF_IMG_NIGHT1_CARD, FNAF_IMG_NIGHT2_CARD, FNAF_IMG_NIGHT3_CARD,
        FNAF_IMG_NIGHT4_CARD, FNAF_IMG_NIGHT5_CARD, FNAF_IMG_NIGHT6_CARD,
        FNAF_IMG_NIGHT7_CARD
    };

    if ((night >= 1) && (night <= 7)) {
        fnaf_render_draw_handle(render, cards[night - 1], 0, 0,
                                FNAF_FRAME_WIDTH, FNAF_FRAME_HEIGHT);
    }
}

/* ------------------------------------------------------------------ */

fnaf_color fnaf_render_clear_color(const fnaf_game *game) {
    (void)game;
    return fnaf_color_rgba(0u, 0u, 0u, 255u);
}

void fnaf_render_frame(fnaf_render *render, const fnaf_game *game) {
    const fnaf_camera_system *cameras = fnaf_game_get_cameras(game);
    fnaf_game_state state = fnaf_game_get_state(game);
    int monitor_up = fnaf_cameras_is_monitor_up(cameras);

    render->frame_counter++;

    /*
     * The pan follows the look direction: 120 pixels per second in the slow
     * zone and 300 in the fast one, the way the original's pan follower
     * works. It starts at the left edge, so the night begins looking at the
     * left door.
     */
    {
        float speed = ((render->look_dir > 0.5f) || (render->look_dir < -0.5f))
            ? 300.0f : 120.0f;

        render->pan_x += render->look_dir * speed * (1.0f / 60.0f);
        if (render->pan_x < 0.0f) {
            render->pan_x = 0.0f;
        }
        if (render->pan_x > (float)FNAF_OFFICE_PAN) {
            render->pan_x = (float)FNAF_OFFICE_PAN;
        }
    }

    /* The state machine of the office effects. */
    if (render->previous_monitor && !monitor_up) {
        /* The tablet has just been put down: the dark wipe starts and the
         * "random for pic" roll is refreshed. */
        render->wipe_active = 1;
        render->wipe_frame = 0;
        render->raise_active = 0;
        render->previous_camera = -1;
        render->golden_roll = 1 + (int)(render->frame_counter % 100);
    }
    render->previous_monitor = monitor_up;

    if (render->wipe_active) {
        render->wipe_frame++;
        if (render->wipe_frame >= 11) {
            render->wipe_active = 0;
            render->wipe_frame = -1;
        }
    }

    fnaf_gfx_clear(&render->target, fnaf_render_clear_color(game));

    switch (state) {
    case FNAF_STATE_MENU:
    case FNAF_STATE_DISCLAIMER:
        fnaf_render_menu(render);
        break;

    case FNAF_STATE_INTRO_AD:
        fnaf_render_draw_handle(render, FNAF_IMG_INTRO_AD, 0, 0,
                                FNAF_FRAME_WIDTH, FNAF_FRAME_HEIGHT);
        break;

    case FNAF_STATE_NIGHT_START:
        fnaf_render_night_card(render, fnaf_game_get_night(game));
        break;

    case FNAF_STATE_PLAYING:
    case FNAF_STATE_POWER_OUT:
    case FNAF_STATE_NIGHT_COMPLETE:
        if (monitor_up) {
            fnaf_render_cameras(render, game);
        } else {
            fnaf_render_office(render, game);
        }
        break;

    case FNAF_STATE_GAME_OVER:
        fnaf_render_draw_handle(render, FNAF_IMG_GAMEOVER_BG, 0, 0,
                                FNAF_FRAME_WIDTH, FNAF_FRAME_HEIGHT);
        fnaf_render_draw(render, FNAF_IMG_GAMEOVER_TX, 537, 345);
        break;

    case FNAF_STATE_JUMPSCARE:
        fnaf_render_draw_handle(render, FNAF_IMG_CREEPY_FACE, 0, 0,
                                FNAF_FRAME_WIDTH, FNAF_FRAME_HEIGHT);
        break;

    default:
        break;
    }
}
