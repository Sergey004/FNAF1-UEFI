/*
 * fnaf_rooms.c - the room table.
 *
 * Ported from the reference's Room.cpp.
 */
#include "include/fnaf_rooms.h"

#include <stddef.h>
#include <stdint.h>

static const fnaf_room_info g_rooms[15] = {
    { FNAF_ROOM_SHOW_STAGE,       "Show Stage",     FNAF_CAM_1A },
    { FNAF_ROOM_DINING_AREA,      "Dining Area",    FNAF_CAM_1B },
    { FNAF_ROOM_PIRATE_COVE,      "Pirate Cove",    FNAF_CAM_1C },
    { FNAF_ROOM_WEST_HALL,        "West Hall",      FNAF_CAM_2A },
    { FNAF_ROOM_WEST_HALL_CORNER, "W. Hall Corner", FNAF_CAM_2B },
    { FNAF_ROOM_SUPPLY_CLOSET,    "Supply Closet",  FNAF_CAM_3  },
    { FNAF_ROOM_EAST_HALL,        "East Hall",      FNAF_CAM_4A },
    { FNAF_ROOM_EAST_HALL_CORNER, "E. Hall Corner", FNAF_CAM_4B },
    { FNAF_ROOM_BACKSTAGE,        "Backstage",      FNAF_CAM_5  },
    { FNAF_ROOM_KITCHEN,          "Kitchen",        FNAF_CAM_6  },
    { FNAF_ROOM_RESTROOMS,        "Restrooms",      FNAF_CAM_7  },
    { FNAF_ROOM_LEFT_DOOR,        "Left Door",      FNAF_CAM_OFF },
    { FNAF_ROOM_RIGHT_DOOR,       "Right Door",     FNAF_CAM_OFF },
    { FNAF_ROOM_OFFICE,           "Office",         FNAF_CAM_OFF },
    { FNAF_ROOM_NONE,             "None",           FNAF_CAM_OFF }
};

static const fnaf_room_connection g_connections[26] = {
    { FNAF_ROOM_SHOW_STAGE,       FNAF_ROOM_DINING_AREA },
    { FNAF_ROOM_DINING_AREA,      FNAF_ROOM_SHOW_STAGE },
    { FNAF_ROOM_DINING_AREA,      FNAF_ROOM_BACKSTAGE },
    { FNAF_ROOM_DINING_AREA,      FNAF_ROOM_PIRATE_COVE },
    { FNAF_ROOM_DINING_AREA,      FNAF_ROOM_RESTROOMS },
    { FNAF_ROOM_DINING_AREA,      FNAF_ROOM_EAST_HALL },
    { FNAF_ROOM_DINING_AREA,      FNAF_ROOM_WEST_HALL },
    { FNAF_ROOM_BACKSTAGE,        FNAF_ROOM_DINING_AREA },
    { FNAF_ROOM_PIRATE_COVE,      FNAF_ROOM_DINING_AREA },
    { FNAF_ROOM_RESTROOMS,        FNAF_ROOM_DINING_AREA },
    { FNAF_ROOM_RESTROOMS,        FNAF_ROOM_KITCHEN },
    { FNAF_ROOM_RESTROOMS,        FNAF_ROOM_EAST_HALL },
    { FNAF_ROOM_KITCHEN,          FNAF_ROOM_RESTROOMS },
    { FNAF_ROOM_WEST_HALL,        FNAF_ROOM_DINING_AREA },
    { FNAF_ROOM_WEST_HALL,        FNAF_ROOM_SUPPLY_CLOSET },
    { FNAF_ROOM_WEST_HALL,        FNAF_ROOM_WEST_HALL_CORNER },
    { FNAF_ROOM_SUPPLY_CLOSET,    FNAF_ROOM_WEST_HALL },
    { FNAF_ROOM_WEST_HALL_CORNER, FNAF_ROOM_WEST_HALL },
    { FNAF_ROOM_WEST_HALL_CORNER, FNAF_ROOM_LEFT_DOOR },
    { FNAF_ROOM_EAST_HALL,        FNAF_ROOM_DINING_AREA },
    { FNAF_ROOM_EAST_HALL,        FNAF_ROOM_RESTROOMS },
    { FNAF_ROOM_EAST_HALL,        FNAF_ROOM_EAST_HALL_CORNER },
    { FNAF_ROOM_EAST_HALL_CORNER, FNAF_ROOM_EAST_HALL },
    { FNAF_ROOM_EAST_HALL_CORNER, FNAF_ROOM_RIGHT_DOOR },
    { FNAF_ROOM_LEFT_DOOR,        FNAF_ROOM_OFFICE },
    { FNAF_ROOM_RIGHT_DOOR,       FNAF_ROOM_OFFICE }
};

int fnaf_room_get_room_count(void) {
    /* The "none" room is not counted. */
    return 14;
}

const fnaf_room_info *fnaf_room_get_room(int index) {
    if ((index < 0) || (index >= 15)) {
        return NULL;
    }
    return &g_rooms[index];
}

fnaf_room_id fnaf_room_get_camera_room(fnaf_camera_id camera) {
    int i;

    if (camera == FNAF_CAM_OFF) {
        return FNAF_ROOM_NONE;
    }

    for (i = 0; i < 15; i++) {
        if (g_rooms[i].camera == camera) {
            return g_rooms[i].id;
        }
    }
    return FNAF_ROOM_NONE;
}

int fnaf_room_are_connected(fnaf_room_id from, fnaf_room_id to) {
    int i;

    for (i = 0; i < 26; i++) {
        if ((g_connections[i].from == from) && (g_connections[i].to == to)) {
            return 1;
        }
    }
    return 0;
}

int fnaf_room_is_left_side_room(fnaf_room_id room) {
    switch (room) {
    case FNAF_ROOM_WEST_HALL:
    case FNAF_ROOM_WEST_HALL_CORNER:
    case FNAF_ROOM_SUPPLY_CLOSET:
    case FNAF_ROOM_LEFT_DOOR:
        return 1;
    default:
        return 0;
    }
}

int fnaf_room_is_right_side_room(fnaf_room_id room) {
    switch (room) {
    case FNAF_ROOM_EAST_HALL:
    case FNAF_ROOM_EAST_HALL_CORNER:
    case FNAF_ROOM_RIGHT_DOOR:
        return 1;
    default:
        return 0;
    }
}
