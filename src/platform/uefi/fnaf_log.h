/*
 * fnaf_log.h - diagnostic log with a RAM ring buffer.
 *
 * The log exists because the game has to be debuggable on somebody else's
 * hardware: firmware revision, GOP modes, input devices, worst frame time
 * and dropped input reports all go here. Writing to the FAT device inside
 * the frame loop is forbidden by the spec - it causes visible stalls - so
 * the log lives in RAM and is flushed at safe points only (after the first
 * frame, on exit, and on a fatal error).
 */
#ifndef FNAF_LOG_H
#define FNAF_LOG_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Initialise the ring buffer and the serial port. */
void fnaf_log_init(void);

/* Append a line (a newline is added automatically). */
void fnaf_log_write(const char *msg);

/* printf-style append, with a small subset of the format: %s %d %u %x %c %% */
void fnaf_log_printf(const char *fmt, ...);

/* Write the accumulated log to the log file next to the boot image. */
void fnaf_log_flush(void);

/* Serial-only write, used before the file system is available. */
void fnaf_log_serial(const char *msg);

#ifdef __cplusplus
}
#endif

#endif /* FNAF_LOG_H */
