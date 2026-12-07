/*
 * fnaf_rooms.h - the room table.
 *
 * Ported from the reference's Room.cpp.
 *
 * The connection table is informational only: the animatronics follow their
 * own hard-coded graphs, not this one.
 */
#ifndef FNAF_ROOMS_H
#define FNAF_ROOMS_H

#include "fnaf_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The number of rooms, excluding the "none" room. */
int fnaf_room_get_room_count(void);

const fnaf_room_info *fnaf_room_get_room(int index);

/* The room a camera looks at. */
fnaf_room_id fnaf_room_get_camera_room(fnaf_camera_id camera);

int fnaf_room_are_connected(fnaf_room_id from, fnaf_room_id to);

int fnaf_room_is_left_side_room(fnaf_room_id room);
int fnaf_room_is_right_side_room(fnaf_room_id room);

#ifdef __cplusplus
}
#endif

#endif /* FNAF_ROOMS_H */
