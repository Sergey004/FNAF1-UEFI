/*
 * fnaf_libc.h - the minimal freestanding runtime the game needs.
 *
 * The UEFI build has no libc: clang is invoked with -ffreestanding and
 * -nostdlib, so every libc function the code calls has to exist here.
 * Only what is genuinely used is provided, as the spec requires.
 */
#ifndef FNAF_LIBC_H
#define FNAF_LIBC_H

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void  *fnaf_memcpy(void *dst, const void *src, size_t n);
void  *fnaf_memmove(void *dst, const void *src, size_t n);
void  *fnaf_memset(void *dst, int value, size_t n);
int    fnaf_memcmp(const void *a, const void *b, size_t n);
size_t fnaf_strlen(const char *s);
int    fnaf_strcmp(const char *a, const char *b);
char  *fnaf_strcpy(char *dst, const char *src);
char  *fnaf_strncpy(char *dst, const char *src, size_t n);
int    fnaf_atoi(const char *s);

/* Formatted output into a caller-provided buffer. Returns the number of
 * characters written, excluding the terminating NUL, or -1 on overflow. */
int fnaf_vsnprintf(char *buffer, size_t size, const char *fmt, va_list args);
int fnaf_snprintf(char *buffer, size_t size, const char *fmt, ...);

/* Math helpers. These are the only transcendental functions the game uses;
 * they are implemented locally so that no libm is required. */
float fnaf_powf(float base, float exponent);
float fnaf_log10f(float value);
float fnaf_sinf(float radians);
float fnaf_cosf(float radians);
float fnaf_floorf(float value);
float fnaf_fabsf(float value);

#ifdef __cplusplus
}
#endif

#endif /* FNAF_LIBC_H */
