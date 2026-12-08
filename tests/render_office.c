/*
 * render_office.c - a host test that renders the office view.
 *
 * It opens the pak, decodes the office textures and draws the office into
 * a frame buffer, writing the result as a PPM image. It is the quickest
 * way to check the renderer without a machine.
 *
 * Usage: fnaf_render_office <pak> <output.ppm>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../core/include/fnaf_game.h"
#include "../../core/include/fnaf_pak.h"
#include "../../core/include/fnaf_shell.h"
#include "../../gfx/include/fnaf_gfx.h"
#include "../../platform/platform.h"
#include "../../render/include/fnaf_render.h"
#include "../../render/include/fnaf_textures.h"
#include "../src/platform/host/fnaf_host.h"

int main(int argc, char **argv) {
    fnaf_pak           pak;
    fnaf_game          game;
    fnaf_shell         shell;
    fnaf_texture_cache textures;
    fnaf_render        render;
    fnaf_image         target;
    uint8_t           *pixels;
    const char        *pak_path = (argc > 1) ? argv[1] : "../fnaf1.pak";
    const char        *out_path = (argc > 2) ? argv[2] : "/tmp/office.ppm";

    fnaf_host_init();
    fnaf_platform_seed_random(42u);

    if (fnaf_pak_open(&pak, pak_path) != 0) {
        fprintf(stderr, "cannot open %s\n", pak_path);
        return 1;
    }
    printf("pak: %u textures, %u sounds\n",
           (unsigned)pak.texture_count, (unsigned)pak.sound_count);

    fnaf_textures_init(&textures, &pak);
    fnaf_render_init(&render, &textures);

    pixels = (uint8_t *)calloc((size_t)FNAF_SCREEN_WIDTH * FNAF_SCREEN_HEIGHT * 4u, 1u);
    target.width = FNAF_SCREEN_WIDTH;
    target.height = FNAF_SCREEN_HEIGHT;
    target.stride = FNAF_SCREEN_WIDTH * 4u;
    target.pixels = pixels;
    target.opaque = 1;
    render.target = target;
    render.textures = &textures;

    memset(&game, 0, sizeof(game));
    fnaf_game_init(&game, 1);
    /* The night card lasts three seconds; after that the office is shown. */
    {
        int i;

        for (i = 0; i < 200; i++) {
            fnaf_game_tick(&game);
        }
    }
    printf("game state %d\n", (int)fnaf_game_get_state(&game));

    printf("drawing the office\n");
    fnaf_render_frame(&render, &game);
    printf("office drawn\n");

    /* Write the PPM. */
    {
        FILE *file = fopen(out_path, "wb");
        uint32_t x;
        uint32_t y;

        if (file == NULL) {
            fprintf(stderr, "cannot write %s\n", out_path);
            return 1;
        }
        fprintf(file, "P6\n%u %u\n255\n",
                (unsigned)FNAF_SCREEN_WIDTH, (unsigned)FNAF_SCREEN_HEIGHT);
        for (y = 0u; y < FNAF_SCREEN_HEIGHT; y++) {
            for (x = 0u; x < FNAF_SCREEN_WIDTH; x++) {
                const uint8_t *pixel = pixels + ((size_t)y * FNAF_SCREEN_WIDTH + x) * 4u;

                fputc(pixel[2], file);
                fputc(pixel[1], file);
                fputc(pixel[0], file);
            }
        }
        fclose(file);
        printf("wrote %s\n", out_path);
    }

    free(pixels);
    fnaf_textures_shutdown(&textures);
    fnaf_pak_close(&pak);
    fnaf_host_shutdown();
    (void)shell;
    return 0;
}
