/*
 * fnaf_host.h - helpers the host backend offers to the tests.
 */
#ifndef FNAF_HOST_H
#define FNAF_HOST_H

#include <stdint.h>

#include "../platform.h"

#ifdef __cplusplus
extern "C" {
#endif

/* One scripted input event. */
typedef struct {
    uint64_t frame;   /* frame at which the event fires */
    fnaf_key key;
    int      pressed;
} fnaf_host_input_script;

void fnaf_host_init(void);
void fnaf_host_shutdown(void);

/* One scripted mouse step. */
typedef struct {
    uint64_t frame;
    int      x;
    int      y;
    int      buttons;
} fnaf_host_mouse_script;

void fnaf_host_set_input_script(fnaf_host_input_script *script, uint32_t length, int repeat);
void fnaf_host_set_mouse_script(fnaf_host_mouse_script *script, uint32_t length, int repeat);

int      fnaf_host_open_ppm(const char *path);
int      fnaf_host_write_ppm_frame(void);
uint32_t fnaf_host_ppm_frames(void);

int fnaf_host_open_wav(const char *path, uint32_t sample_rate);
void fnaf_host_close_wav(void);

#ifdef __cplusplus
}
#endif

#endif /* FNAF_HOST_H */
