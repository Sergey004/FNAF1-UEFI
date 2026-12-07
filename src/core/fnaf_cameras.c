/*
 * fnaf_cameras.c - the camera monitor.
 *
 * Ported from the reference's CameraSystem.cpp.
 */
#include "include/fnaf_cameras.h"

#include <stdint.h>

static const char *const g_camera_names[12] = {
    "CAM 1A", "CAM 1B", "CAM 1C", "CAM 2A", "CAM 2B", "CAM 3",
    "CAM 4A", "CAM 4B", "CAM 5",  "CAM 6",  "CAM 7",  "OFF"
};

void fnaf_cameras_reset(fnaf_camera_system *cameras) {
    cameras->monitor_up = 0;
    cameras->current_camera = FNAF_CAM_OFF;
}

int fnaf_cameras_toggle_monitor(fnaf_camera_system *cameras) {
    cameras->monitor_up = !cameras->monitor_up;

    if (!cameras->monitor_up) {
        cameras->current_camera = FNAF_CAM_OFF;
    } else if (cameras->current_camera == FNAF_CAM_OFF) {
        cameras->current_camera = FNAF_CAM_1A;
    }
    return cameras->monitor_up;
}

void fnaf_cameras_set_monitor_up(fnaf_camera_system *cameras, int up) {
    cameras->monitor_up = up;
    if (!up) {
        cameras->current_camera = FNAF_CAM_OFF;
    }
}

void fnaf_cameras_switch_camera(fnaf_camera_system *cameras, fnaf_camera_id camera) {
    if ((camera >= FNAF_CAM_1A) && (camera <= FNAF_CAM_7)) {
        cameras->current_camera = camera;
        if (!cameras->monitor_up) {
            cameras->monitor_up = 1;
        }
    }
}

int fnaf_cameras_is_monitor_up(const fnaf_camera_system *cameras) {
    return cameras->monitor_up;
}

fnaf_camera_id fnaf_cameras_get_current_camera(const fnaf_camera_system *cameras) {
    return cameras->current_camera;
}

int fnaf_cameras_is_viewing_camera(const fnaf_camera_system *cameras, fnaf_camera_id camera) {
    return cameras->monitor_up && (cameras->current_camera == camera);
}

int fnaf_cameras_is_viewing_pirate_cove(const fnaf_camera_system *cameras) {
    return fnaf_cameras_is_viewing_camera(cameras, FNAF_CAM_1C);
}

const char *fnaf_cameras_get_camera_name(fnaf_camera_id camera) {
    if ((camera >= FNAF_CAM_1A) && (camera <= FNAF_CAM_OFF)) {
        return g_camera_names[camera];
    }
    return "UNKNOWN";
}
