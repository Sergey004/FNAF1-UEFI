/*
 * fnaf_cameras.h - the camera monitor.
 *
 * Ported from the reference's CameraSystem.
 *
 * Note the difference between the two ways of raising the monitor:
 * fnaf_cameras_toggle_monitor selects the default camera when the monitor
 * comes up, while fnaf_cameras_set_monitor_up does not. The game relies on
 * that difference.
 */
#ifndef FNAF_CAMERAS_H
#define FNAF_CAMERAS_H

#include "fnaf_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int          monitor_up;
    fnaf_camera_id current_camera;
} fnaf_camera_system;

void fnaf_cameras_reset(fnaf_camera_system *cameras);

/* Raise or lower the monitor. Returns the new state. */
int fnaf_cameras_toggle_monitor(fnaf_camera_system *cameras);

/* Raise or lower the monitor without selecting a default camera. */
void fnaf_cameras_set_monitor_up(fnaf_camera_system *cameras, int up);

/* Select a camera. This raises the monitor if it was down. */
void fnaf_cameras_switch_camera(fnaf_camera_system *cameras, fnaf_camera_id camera);

int fnaf_cameras_is_monitor_up(const fnaf_camera_system *cameras);
fnaf_camera_id fnaf_cameras_get_current_camera(const fnaf_camera_system *cameras);
int fnaf_cameras_is_viewing_camera(const fnaf_camera_system *cameras, fnaf_camera_id camera);
int fnaf_cameras_is_viewing_pirate_cove(const fnaf_camera_system *cameras);

const char *fnaf_cameras_get_camera_name(fnaf_camera_id camera);

#ifdef __cplusplus
}
#endif

#endif /* FNAF_CAMERAS_H */
