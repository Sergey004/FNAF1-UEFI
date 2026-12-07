/*
 * fnaf_hotspots.h - the clickable areas of the screen.
 *
 * The original PC game is played with the mouse: the doors and the lights
 * are buttons on the left and the right of the office view, the camera
 * tablet is opened by moving the cursor to the strip at the bottom, and the
 * cameras are picked by clicking their labels on the map.
 *
 * This module holds the rectangles of those areas and the tests that decide
 * whether the cursor is inside one. The renderer uses the same rectangles to
 * draw the buttons, so what is clicked and what is drawn can never drift
 * apart.
 */
#ifndef FNAF_HOTSPOTS_H
#define FNAF_HOTSPOTS_H

#include <stdint.h>

#include "platform.h"

#ifdef __cplusplus
extern "C" {
#endif

/* A rectangle in framebuffer pixels. */
typedef struct {
    int x;
    int y;
    int width;
    int height;
} fnaf_rect;

/* The interactive elements of the office view. */
typedef enum {
    FNAF_HOTSPOT_NONE = 0,
    FNAF_HOTSPOT_LEFT_DOOR,
    FNAF_HOTSPOT_LEFT_LIGHT,
    FNAF_HOTSPOT_RIGHT_DOOR,
    FNAF_HOTSPOT_RIGHT_LIGHT,
    FNAF_HOTSPOT_TABLET,      /* the strip that raises the camera tablet */
    FNAF_HOTSPOT_MUTE_CALL,
    FNAF_HOTSPOT_CAMERA_MAP,  /* the map of the camera tablet */
    FNAF_HOTSPOT_COUNT
} fnaf_hotspot_id;

/* The rectangles of the office view. */
extern const fnaf_rect g_office_hotspots[FNAF_HOTSPOT_COUNT];

/*
 * The rectangles of the camera labels on the tablet's map. There are
 * eleven cameras; the entry for a camera that is not on the map is empty.
 */
#define FNAF_CAMERA_HOTSPOT_COUNT 11
extern const fnaf_rect g_camera_hotspots[FNAF_CAMERA_HOTSPOT_COUNT];

/* 1 if the point is inside the rectangle. */
int fnaf_rect_contains(const fnaf_rect *rect, int x, int y);

/*
 * The hotspot under the cursor, or FNAF_HOTSPOT_NONE. The tablet strip is
 * only hit in the office view; the camera map only in the tablet view.
 */
fnaf_hotspot_id fnaf_hotspot_at(int x, int y, int tablet_up);

/*
 * The camera whose label is under the cursor, or -1. Only meaningful when
 * the tablet is up.
 */
int fnaf_hotspot_camera_at(int x, int y);

#ifdef __cplusplus
}
#endif

#endif /* FNAF_HOTSPOTS_H */
