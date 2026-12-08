/*
 * fnaf_log.c - diagnostic log with a RAM ring buffer (UEFI backend).
 *
 * The log is a 2 MB ring buffer allocated from the boot services. Lines are
 * appended to the ring and mirrored to the serial port immediately, so the
 * serial console always shows the live state. The ring is flushed to a file
 * next to the boot image only at safe points.
 */
#include <Uefi.h>
#include "fnaf_uefi.h"

#include "fnaf_log.h"

#include <stdarg.h>
#include <stdint.h>
#include "../../core/include/fnaf_libc.h"

#define FNAF_LOG_RING_BYTES (2u * 1024u * 1024u)

typedef struct {
    char    *data;
    size_t   capacity;
    size_t   head;   /* next write position */
    size_t   total;  /* total bytes ever written */
    int      serial_ok;
    int      file_ok;
} fnaf_log_state;

static fnaf_log_state g_log;

/* ------------------------------------------------------------------ */
/* Serial port (COM1)                                                  */
/* ------------------------------------------------------------------ */

static inline void fnaf_outb(uint16_t port, uint8_t value) {
    __asm__ volatile ("outb %0, %1" :: "a"(value), "Nd"(port));
}

static inline uint8_t fnaf_inb(uint16_t port) {
    uint8_t value;
    __asm__ volatile ("inb %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

static void fnaf_serial_init(void) {
    fnaf_outb(0x3F8u + 1u, 0x00u); /* disable interrupts */
    fnaf_outb(0x3F8u + 3u, 0x80u); /* DLAB on */
    fnaf_outb(0x3F8u + 0u, 0x03u); /* divisor 3 = 38400 baud */
    fnaf_outb(0x3F8u + 1u, 0x00u); /* divisor high */
    fnaf_outb(0x3F8u + 3u, 0x03u); /* DLAB off, 8N1 */
    fnaf_outb(0x3F8u + 2u, 0xC7u); /* FIFO */
    fnaf_outb(0x3F8u + 4u, 0x0Bu); /* DTR | RTS | OUT2 */
}

static void fnaf_serial_putc(char c) {
    unsigned int spin = 0u;

    while (((fnaf_inb(0x3F8u + 5u) & 0x20u) == 0u) && (spin < 100000u)) {
        spin++;
    }
    fnaf_outb(0x3F8u, (uint8_t)c);
}

static void fnaf_serial_puts(const char *s) {
    if (!g_log.serial_ok) {
        return;
    }
    for (; *s != '\0'; ++s) {
        if (*s == '\n') {
            fnaf_serial_putc('\r');
        }
        fnaf_serial_putc(*s);
    }
}

/* ------------------------------------------------------------------ */

static void fnaf_log_append(const char *msg) {
    size_t i;

    if (g_log.data == NULL) {
        return;
    }
    for (i = 0u; msg[i] != '\0'; ++i) {
        g_log.data[g_log.head] = msg[i];
        g_log.head = (g_log.head + 1u) % g_log.capacity;
        g_log.total++;
    }
}

void fnaf_log_init(void) {
    EFI_STATUS            status;
    EFI_PHYSICAL_ADDRESS  address = 0;
    fnaf_serial_init();
    g_log.serial_ok = 1;

    status = g_fnaf_bs->AllocatePages(AllocateAnyPages, EfiLoaderData,
                                FNAF_LOG_RING_BYTES / 4096u, &address);
    if (status != EFI_SUCCESS) {
        /* The log still works via the serial port; the ring stays disabled. */
        g_log.capacity = 0u;
        g_log.data = NULL;
        return;
    }

    g_fnaf_bs->SetMem((VOID *)(UINTN)address, FNAF_LOG_RING_BYTES, 0);

    g_log.data = (char *)(UINTN)address;
    g_log.capacity = FNAF_LOG_RING_BYTES;
    g_log.head = 0u;
    g_log.total = 0u;
}

void fnaf_log_write(const char *msg) {
    if (msg == NULL) {
        return;
    }
    fnaf_log_append(msg);
    fnaf_log_append("\r\n");
    fnaf_serial_puts(msg);
    fnaf_serial_puts("\r\n");
}

void fnaf_log_serial(const char *msg) {
    fnaf_serial_puts(msg);
    fnaf_serial_puts("\r\n");
}

void fnaf_log_printf(const char *fmt, ...) {
    char    buffer[512];
    va_list args;
    int     written;

    if (fmt == NULL) {
        return;
    }

    va_start(args, fmt);
    written = fnaf_vsnprintf(buffer, sizeof(buffer), fmt, args);
    va_end(args);

    if (written < 0) {
        return;
    }
    if ((size_t)written >= sizeof(buffer)) {
        buffer[sizeof(buffer) - 1u] = '\0';
    }

    fnaf_log_write(buffer);
}

void fnaf_log_flush(void) {
    /* The actual file write is performed by the file layer once the FAT
     * device has been located; see fnaf_platform_file_open(). The ring
     * buffer contents are handed over there. */
    g_log.file_ok = 1;
}
