/*
 * fnaf_render.h - the renderer.
 *
 * The renderer draws the office view and the camera view into the frame
 * buffer of the platform layer. The asset names and the layout follow the
 * reference project's GameRender.
 */
#ifndef FNAF_RENDER_H
#define FNAF_RENDER_H

#include "../core/include/fnaf_game.h"
#include "../core/include/fnaf_menu.h"
#include "../core/include/fnaf_pak.h"
#include "../gfx/include/fnaf_gfx.h"
#include "fnaf_textures.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The screen size of the game. */
#define FNAF_SCREEN_WIDTH  1280
#define FNAF_SCREEN_HEIGHT 720

/* The office scene is 1600 pixels wide and is shown through a window. */
#define FNAF_OFFICE_WIDTH  1600
#define FNAF_OFFICE_PAN    320

typedef struct {
    fnaf_texture_cache *textures;
    fnaf_image          target;
    float               look_dir;      /* -1 to 1 */
    float               pan_x;         /* the horizontal pan of the office */
    float               time;          /* the seconds since the start */
    int                 frame_counter;
    int                 previous_camera;
    int                 previous_monitor;
    int                 golden_roll;
    int                 feed_roll;
    int                 golden_freddy_in_office;
    int                 phone_playing;

    /* The office effects. */
    int                 wipe_active;
    int                 wipe_frame;
    int                 raise_active;
    int                 raise_frame;
    int                 flash_active;
    int                 flash_frame;

    /* Golden Freddy poster armed state (kill arm live -> CAM 2B always shows him). */
    int                 golden_poster_armed;
    /* Camera switch flash brightness, 0..100 percent. */
    int                 cam_flash_percent;
    /* Pre-selected camera on the map (console highlight). */
    int                 cam_highlight;

    /* Camera feed roll timer (re-rolls every 1 second). */
    float               feed_t;
    float               last_time;
} fnaf_render;

/* Set the renderer up. */
void fnaf_render_init(fnaf_render *render, fnaf_texture_cache *textures);

/* Draw a frame for the given game state. */
void fnaf_render_frame(fnaf_render *render, const fnaf_game *game);

/* Shell screens (owned by the shell, not by the game logic). */
void fnaf_render_disclaimer(fnaf_render *render, int blink_on);
void fnaf_render_title(fnaf_render *render, const fnaf_menu *menu,
                        int has_save, int stars);
void fnaf_render_intro_ad(fnaf_render *render);
void fnaf_render_customize(fnaf_render *render,
                           const int32_t levels[4], int32_t sel);

/* Sprite-strip glyph data (from the reference's PakAssets.h / counter objects). */
typedef struct {
    int handle;
    int w;
    int h;
} strip_glyph_t;

typedef struct {
    const strip_glyph_t *glyphs;
    int count;
    int uniform;
    int base_idx;
} sprite_strip_t;

/* Sprite-strip text (the game's real counter fonts from the pak). */
void fnaf_render_draw_strip_text(fnaf_render *render, const sprite_strip_t *strip,
                                 float x, float y, const char *text, fnaf_color color, float scale);
float fnaf_render_measure_strip_text(const sprite_strip_t *strip, const char *text, float scale);
void fnaf_render_draw_strip_centered(fnaf_render *render, const sprite_strip_t *strip,
                                     float cx, float y, const char *text, fnaf_color color, float scale);

/* The colour the screen is cleared with for the given state. */
fnaf_color fnaf_render_clear_color(const fnaf_game *game);

/* Per-frame timing instrumentation (Stage 3a, step 1). */
typedef enum {
    FNAF_TIMING_COMPOSITE,
    FNAF_TIMING_PERSPECTIVE,
    FNAF_TIMING_PRESENT,
    FNAF_TIMING_COUNT
} fnaf_timing_stage_id;

/* Record TSC ticks spent in a render stage. Call from any platform backend. */
void fnaf_timing_record(fnaf_timing_stage_id stage, uint64_t tsc);

/* Print accumulated timing stats to the diagnostic log and reset counters.
 * Should be called periodically (e.g. once per second). */
void fnaf_timing_log(void);

/* Number of texture decoder calls in the current frame (should be 0). */
uint32_t fnaf_timing_decoder_calls(void);
void fnaf_timing_decoder_calls_inc(void);
void fnaf_timing_decoder_frame_end(void);

#ifdef __cplusplus
}
#endif

#endif /* FNAF_RENDER_H */
