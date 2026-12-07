/*
 * fnaf_hotspots.c - the clickable areas of the screen.
 *
 * The rectangles are in the 1280x720 frame buffer of the game. They follow
 * the layout of the original PC game: the two door and light buttons sit at
 * the left and the right edge of the office view, the tablet strip runs
 * along the bottom, and the camera labels sit on the map of the tablet.
 */
#include "include/fnaf_hotspots.h"

#include <stddef.h>

/*
 * The office view: the left and the right door and light buttons, the
 * strip that opens the tablet, and the mute button of the phone call.
 */
const fnaf_rect g_office_hotspots[FNAF_HOTSPOT_COUNT] = {
    {    0,    0,    0,    0 }, /* none */
    {    0,  300,   96,  160 }, /* left door */
    {    0,  460,   96,   80 }, /* left light */
    { 1184,  300,   96,  160 }, /* right door */
    { 1184,  460,   96,   80 }, /* right light */
    {  440,  660,  400,   60 }, /* tablet strip */
    {   32,   24,  150,   48 }, /* mute call */
    {    0,    0,    0,    0 }  /* the camera map has its own rectangles */
};

/*
 * The camera labels on the tablet's map. The positions follow the map
 * layout of the original game: 1A, 1B and 1C on the top row, 2A and 2B on
 * the left, 3 below them, 4A and 4B on the right, 5, 6 and 7 in the middle.
 */
const fnaf_rect g_camera_hotspots[FNAF_CAMERA_HOTSPOT_COUNT] = {
    { 470,  150,  70,  40 }, /* CAM 1A */
    { 610,  150,  70,  40 }, /* CAM 1B */
    { 750,  150,  70,  40 }, /* CAM 1C */
    { 380,  260,  70,  40 }, /* CAM 2A */
    { 300,  340,  70,  40 }, /* CAM 2B */
    { 380,  420,  70,  40 }, /* CAM 3  */
    { 820,  260,  70,  40 }, /* CAM 4A */
    { 880,  340,  70,  40 }, /* CAM 4B */
    { 540,  470,  70,  40 }, /* CAM 5  */
    { 700,  470,  70,  40 }, /* CAM 6  */
    { 860,  470,  70,  40 }  /* CAM 7  */
};

int fnaf_rect_contains(const fnaf_rect *rect, int x, int y) {
    if (rect == NULL) {
        return 0;
    }
    if ((rect->width <= 0) || (rect->height <= 0)) {
        return 0;
    }
    if ((x < rect->x) || (x >= rect->x + rect->width)) {
        return 0;
    }
    if ((y < rect->y) || (y >= rect->y + rect->height)) {
        return 0;
    }
    return 1;
}

fnaf_hotspot_id fnaf_hotspot_at(int x, int y, int tablet_up) {
    if (tablet_up) {
        /* With the tablet up only the camera labels are clickable. */
        return FNAF_HOTSPOT_CAMERA_MAP;
    }

    if (fnaf_rect_contains(&g_office_hotspots[FNAF_HOTSPOT_LEFT_DOOR], x, y)) {
        return FNAF_HOTSPOT_LEFT_DOOR;
    }
    if (fnaf_rect_contains(&g_office_hotspots[FNAF_HOTSPOT_LEFT_LIGHT], x, y)) {
        return FNAF_HOTSPOT_LEFT_LIGHT;
    }
    if (fnaf_rect_contains(&g_office_hotspots[FNAF_HOTSPOT_RIGHT_DOOR], x, y)) {
        return FNAF_HOTSPOT_RIGHT_DOOR;
    }
    if (fnaf_rect_contains(&g_office_hotspots[FNAF_HOTSPOT_RIGHT_LIGHT], x, y)) {
        return FNAF_HOTSPOT_RIGHT_LIGHT;
    }
    if (fnaf_rect_contains(&g_office_hotspots[FNAF_HOTSPOT_TABLET], x, y)) {
        return FNAF_HOTSPOT_TABLET;
    }
    if (fnaf_rect_contains(&g_office_hotspots[FNAF_HOTSPOT_MUTE_CALL], x, y)) {
        return FNAF_HOTSPOT_MUTE_CALL;
    }
    return FNAF_HOTSPOT_NONE;
}

int fnaf_hotspot_camera_at(int x, int y) {
    int i;

    for (i = 0; i < FNAF_CAMERA_HOTSPOT_COUNT; i++) {
        if (fnaf_rect_contains(&g_camera_hotspots[i], x, y)) {
            return i;
        }
    }
    return -1;
}
