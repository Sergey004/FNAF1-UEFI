/*
 * fnaf_libc.c - the minimal freestanding runtime (UEFI backend).
 *
 * Implements exactly the libc surface the game uses. The math functions are
 * simple polynomial/series approximations: they only feed the perspective
 * table and a few visual effects, so full libm accuracy is not required.
 */
#include "fnaf_libc.h"

#include <stdint.h>

#include <emmintrin.h>

/* ------------------------------------------------------------------ */
/* Memory and string                                                   */
/* ------------------------------------------------------------------ */

void *fnaf_memcpy(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;

    /* Copy 16 bytes at a time with SSE2 when both pointers are aligned. */
    if (n >= 16u &&
        (((uintptr_t)d | (uintptr_t)s) & 0xF) == 0u) {
        while (n >= 16u) {
            __m128i v = _mm_load_si128((const __m128i *)(const void *)s);
            _mm_store_si128((__m128i *)(void *)d, v);
            d += 16;
            s += 16;
            n -= 16;
        }
    }

    while (n-- > 0u) {
        *d++ = *s++;
    }
    return dst;
}

void *fnaf_memmove(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;

    if (d == s || n == 0u) {
        return dst;
    }
    if (d < s) {
        return fnaf_memcpy(d, s, n);
    } else {
        d += n;
        s += n;
        while (n-- > 0u) {
            *--d = *--s;
        }
    }
    return dst;
}

void *fnaf_memset(void *dst, int value, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    uint8_t  v = (uint8_t)value;

    /* Fill 16 bytes at a time with SSE2 when aligned. */
    if (n >= 16u && (((uintptr_t)d) & 0xF) == 0u) {
        __m128i v128 = _mm_set1_epi8(v);
        while (n >= 16u) {
            _mm_store_si128((__m128i *)(void *)d, v128);
            d += 16;
            n -= 16;
        }
    }

    while (n-- > 0u) {
        *d++ = v;
    }
    return dst;
}

int fnaf_memcmp(const void *a, const void *b, size_t n) {
    const uint8_t *x = (const uint8_t *)a;
    const uint8_t *y = (const uint8_t *)b;

    while (n-- > 0u) {
        if (*x != *y) {
            return (int)*x - (int)*y;
        }
        x++;
        y++;
    }
    return 0;
}

size_t fnaf_strlen(const char *s) {
    size_t n = 0u;

    while (s[n] != '\0') {
        n++;
    }
    return n;
}

int fnaf_strcmp(const char *a, const char *b) {
    while (*a != '\0' && *a == *b) {
        a++;
        b++;
    }
    return (int)(uint8_t)*a - (int)(uint8_t)*b;
}

char *fnaf_strcpy(char *dst, const char *src) {
    char *out = dst;

    while ((*dst++ = *src++) != '\0') {
        /* nothing */
    }
    return out;
}

char *fnaf_strncpy(char *dst, const char *src, size_t n) {
    size_t i = 0u;

    for (; (i < n) && (src[i] != '\0'); i++) {
        dst[i] = src[i];
    }
    for (; i < n; i++) {
        dst[i] = '\0';
    }
    return dst;
}

int fnaf_atoi(const char *s) {
    int result = 0;
    int sign = 1;

    if (s == NULL) {
        return 0;
    }

    /* Skip leading whitespace. */
    while (*s == ' ' || *s == '\t') {
        s++;
    }

    /* Handle optional sign. */
    if (*s == '-') {
        sign = -1;
        s++;
    } else if (*s == '+') {
        s++;
    }

    /* Parse digits. */
    while (*s >= '0' && *s <= '9') {
        result = result * 10 + (*s - '0');
        s++;
    }

    return result * sign;
}

/* ------------------------------------------------------------------ */
/* Formatted output                                                    */
/* ------------------------------------------------------------------ */

typedef struct {
    char   *buffer;
    size_t  size;
    size_t  pos;
    int     overflow;
} fnaf_fmt_state;

static void fnaf_fmt_putc(fnaf_fmt_state *st, char c) {
    if (st->pos + 1u < st->size) {
        st->buffer[st->pos++] = c;
    } else {
        st->overflow = 1;
    }
}

static void fnaf_fmt_puts(fnaf_fmt_state *st, const char *s) {
    while (*s != '\0') {
        fnaf_fmt_putc(st, *s++);
    }
}

static void fnaf_fmt_putu(fnaf_fmt_state *st, uint64_t value, unsigned base, int upper) {
    static const char lower_digits[] = "0123456789abcdef";
    static const char upper_digits[] = "0123456789ABCDEF";
    char                buffer[24];
    int                 pos = 0;
    const char         *digits = upper ? upper_digits : lower_digits;

    if (value == 0u) {
        fnaf_fmt_putc(st, '0');
        return;
    }
    while ((value != 0u) && (pos < (int)sizeof(buffer))) {
        buffer[pos++] = digits[value % base];
        value /= base;
    }
    while (pos-- > 0) {
        fnaf_fmt_putc(st, buffer[pos]);
    }
}

static void fnaf_fmt_puti(fnaf_fmt_state *st, int64_t value) {
    uint64_t magnitude;

    if (value < 0) {
        fnaf_fmt_putc(st, '-');
        magnitude = (uint64_t)(-(value + 1)) + 1u;
    } else {
        magnitude = (uint64_t)value;
    }
    fnaf_fmt_putu(st, magnitude, 10u, 0);
}

static void fnaf_fmt_putf(fnaf_fmt_state *st, double value, int precision) {
    int64_t whole;
    double  fraction;
    int     negative = 0;
    int     i;

    if (value != value) { /* NaN */
        fnaf_fmt_puts(st, "nan");
        return;
    }
    if (value < 0.0) {
        negative = 1;
        value = -value;
    }
    if (value > 1.0e18) {
        fnaf_fmt_puts(st, "inf");
        return;
    }

    whole = (int64_t)value;
    fraction = value - (double)whole;

    if (negative) {
        fnaf_fmt_putc(st, '-');
    }
    fnaf_fmt_puti(st, whole);
    fnaf_fmt_putc(st, '.');
    for (i = 0; i < precision; i++) {
        int digit;
        fraction *= 10.0;
        digit = (int)fraction;
        if (digit < 0) {
            digit = 0;
        }
        if (digit > 9) {
            digit = 9;
        }
        fnaf_fmt_putc(st, (char)('0' + digit));
        fraction -= (double)digit;
    }
}

int fnaf_vsnprintf(char *buffer, size_t size, const char *fmt, va_list args) {
    fnaf_fmt_state st;

    if (buffer == NULL || size == 0u || fmt == NULL) {
        return -1;
    }

    st.buffer = buffer;
    st.size = size;
    st.pos = 0u;
    st.overflow = 0;

    while (*fmt != '\0') {
        if (*fmt != '%') {
            fnaf_fmt_putc(&st, *fmt++);
            continue;
        }
        fmt++;

        {
            int long_flag = 0;
            int width = 0;
            int left_align = 0;

            /* Flags. */
            for (;;) {
                if (*fmt == '-') {
                    left_align = 1;
                    fmt++;
                } else if (*fmt == '0') {
                    fmt++;
                } else if (*fmt == '+' || *fmt == ' ' || *fmt == '#') {
                    fmt++;
                } else {
                    break;
                }
            }

            /* Field width. */
            while ((*fmt >= '0') && (*fmt <= '9')) {
                width = width * 10 + (*fmt - '0');
                fmt++;
            }

            /* Precision is accepted but only used for strings. */
            if (*fmt == '.') {
                fmt++;
                while ((*fmt >= '0') && (*fmt <= '9')) {
                    fmt++;
                }
            }

            while (*fmt == 'l') {
                long_flag = 1;
                fmt++;
            }

            switch (*fmt) {
            case 'd':
            case 'i':
                fnaf_fmt_puti(&st, long_flag ? va_arg(args, long) : (long)va_arg(args, int));
                break;
            case 'u':
                fnaf_fmt_putu(&st, long_flag ? (uint64_t)va_arg(args, unsigned long)
                                            : (uint64_t)va_arg(args, unsigned int), 10u, 0);
                break;
            case 'x':
                fnaf_fmt_putu(&st, long_flag ? (uint64_t)va_arg(args, unsigned long)
                                            : (uint64_t)va_arg(args, unsigned int), 16u, 0);
                break;
            case 'X':
                fnaf_fmt_putu(&st, long_flag ? (uint64_t)va_arg(args, unsigned long)
                                            : (uint64_t)va_arg(args, unsigned int), 16u, 1);
                break;
            case 'c':
                fnaf_fmt_putc(&st, (char)va_arg(args, int));
                break;
            case 's': {
                const char *s = va_arg(args, const char *);
                fnaf_fmt_puts(&st, (s != NULL) ? s : "(null)");
                break;
            }
            case 'f':
                fnaf_fmt_putf(&st, va_arg(args, double), 6);
                break;
            case '%':
                fnaf_fmt_putc(&st, '%');
                break;
            case '\0':
                continue;
            default:
                fnaf_fmt_putc(&st, '%');
                fnaf_fmt_putc(&st, *fmt);
                break;
            }
            if (*fmt != '\0') {
                fmt++;
            }

            /*
             * The width is applied by padding the text that was just
             * written. Zero padding is not distinguished from spaces here;
             * the only widths the game uses are for hexadecimal seeds.
             */
            if (width > 0) {
                size_t written = st.pos;
                size_t start = (written >= (size_t)width) ? (written - (size_t)width) : 0u;
                size_t pad = (size_t)width - (written - start);

                if (left_align) {
                    size_t i;
                    for (i = 0u; i < pad; i++) {
                        fnaf_fmt_putc(&st, ' ');
                    }
                } else {
                    /* Insert the padding in front of the value. */
                    size_t i;
                    char  saved[32];

                    if (pad > sizeof(saved)) {
                        pad = sizeof(saved);
                    }
                    for (i = 0u; i < pad; i++) {
                        saved[i] = '0';
                    }
                    st.pos -= pad;
                    for (i = 0u; i < pad; i++) {
                        fnaf_fmt_putc(&st, saved[i]);
                    }
                }
            }
        }
    }

    if (st.pos < st.size) {
        st.buffer[st.pos] = '\0';
    } else {
        st.overflow = 1;
        st.buffer[st.size - 1u] = '\0';
    }
    return st.overflow ? -1 : (int)st.pos;
}

int fnaf_snprintf(char *buffer, size_t size, const char *fmt, ...) {
    va_list args;
    int     result;

    va_start(args, fmt);
    result = fnaf_vsnprintf(buffer, size, fmt, args);
    va_end(args);
    return result;
}

/* ------------------------------------------------------------------ */
/* Math                                                                */
/* ------------------------------------------------------------------ */

float fnaf_fabsf(float value) {
    return value < 0.0f ? -value : value;
}

float fnaf_floorf(float value) {
    float truncated = (float)(int32_t)value;

    if (value < 0.0f && truncated != value) {
        truncated -= 1.0f;
    }
    return truncated;
}

float fnaf_powf(float base, float exponent) {
    /* Integer exponents are exact and cover the game's actual use. */
    int   negative = 0;
    int32_t n;
    float result = 1.0f;

    if (exponent < 0.0f) {
        negative = 1;
        exponent = -exponent;
    }
    n = (int32_t)(exponent + 0.5f);
    if ((float)n == exponent) {
        int32_t i;
        for (i = 0; i < n; i++) {
            result *= base;
        }
        if (negative && result != 0.0f) {
            result = 1.0f / result;
        }
        return result;
    }

    /* General case: exp(exponent * ln(base)) via a series for ln and exp. */
    {
        float x = base;
        float ln = 0.0f;
        float term;
        int   i;

        if (x <= 0.0f) {
            return 0.0f;
        }
        /* Normalise x into [1, 2). */
        while (x >= 2.0f) {
            x *= 0.5f;
            ln += 0.69314718056f;
        }
        while (x < 1.0f) {
            x *= 2.0f;
            ln -= 0.69314718056f;
        }
        /* ln(1+t) series with t = x - 1 in [0, 1). */
        {
            float t = x - 1.0f;
            float t2 = t * t;
            term = t;
            ln += term;
            for (i = 3; i < 20; i += 2) {
                term *= -t2;
                ln += term / (float)i;
            }
        }

        /* exp(y) series. */
        {
            float y = exponent * ln;
            float sum = 1.0f;
            term = 1.0f;
            for (i = 1; i < 20; i++) {
                term *= y / (float)i;
                sum += term;
            }
            result = sum;
        }
        if (negative && result != 0.0f) {
            result = 1.0f / result;
        }
        return result;
    }
}

float fnaf_log10f(float value) {
    float result = 0.0f;
    float term;
    float t;
    int   i;

    if (value <= 0.0f) {
        return 0.0f;
    }
    /* Normalise into [1, 10). */
    while (value >= 10.0f) {
        value *= 0.1f;
        result += 1.0f;
    }
    while (value < 1.0f) {
        value *= 10.0f;
        result -= 1.0f;
    }
    /* ln(1+t) series. */
    t = value - 1.0f;
    {
        float t2 = t * t;
        float ln = 0.0f;
        term = t;
        ln += term;
        for (i = 3; i < 24; i += 2) {
            term *= -t2;
            ln += term / (float)i;
        }
        result += ln * 0.4342944819f;
    }
    return result;
}

static float fnaf_sinf_core(float x) {
    /* Range reduction to [-pi, pi] followed by a Taylor series. */
    const float two_pi = 6.28318530718f;
    float       term;
    float       sum;
    float       x2;
    int         i;

    while (x > 3.14159265359f) {
        x -= two_pi;
    }
    while (x < -3.14159265359f) {
        x += two_pi;
    }

    x2 = x * x;
    term = x;
    sum = x;
    for (i = 1; i < 8; i++) {
        term *= -x2 / (float)((2 * i) * (2 * i + 1));
        sum += term;
    }
    return sum;
}

float fnaf_sinf(float radians) {
    return fnaf_sinf_core(radians);
}

float fnaf_cosf(float radians) {
    return fnaf_sinf_core(radians + 1.57079632679f);
}
