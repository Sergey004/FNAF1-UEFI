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

#include <Protocol/LoadedImage.h>
#include <Protocol/SimpleFileSystem.h>

#define FNAF_LOG_RING_BYTES (2u * 1024u * 1024u)

typedef struct {
    char    *data;
    size_t   capacity;
    size_t   head;   /* next write position */
    size_t   total;  /* total bytes ever written */
    size_t   last_flushed;  /* bytes already written to the log file */
    int      serial_ok;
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
    g_log.last_flushed = 0u;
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
    EFI_STATUS                      status;
    EFI_HANDLE                      loaded_image_handle;
    EFI_LOADED_IMAGE_PROTOCOL      *loaded_image = NULL;
    EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *fs = NULL;
    EFI_FILE_PROTOCOL              *root = NULL;
    EFI_FILE_PROTOCOL              *file = NULL;
    UINTN                           buf_size;
    size_t                          written = 0u;

    if (g_log.data == NULL) {
        return;
    }

    /* No flush needed if nothing new since last flush. */
    if (g_log.total == g_log.last_flushed) {
        return;
    }

    /* Get the device handle from LoadedImage protocol. */
    status = g_fnaf_bs->HandleProtocol(g_fnaf_image_handle,
                                       &gEfiLoadedImageProtocolGuid,
                                       (VOID **)&loaded_image);
    if (status != EFI_SUCCESS) {
        return;
    }
    loaded_image_handle = loaded_image->DeviceHandle;

    /* Get the file system protocol from the device handle. */
    status = g_fnaf_bs->HandleProtocol(loaded_image_handle,
                                       &gEfiSimpleFileSystemProtocolGuid,
                                       (VOID **)&fs);
    if (status != EFI_SUCCESS) {
        return;
    }

    /* Open (or create) the log file next to the boot image. */
    status = fs->OpenVolume(fs, &root);
    if (status != EFI_SUCCESS) {
        return;
    }
    status = root->Open(root, &file, (CHAR16 *)L"\\EFI\\FNAF\\fnaf_log.txt",
                      EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE |
                      EFI_FILE_MODE_CREATE, 0);
    if (status != EFI_SUCCESS) {
        root->Close(root);
        return;
    }

    /* Seek to end of file (append). */
    status = root->SetPosition(root, 0xFFFFFFFFFFFFFFFFULL);
    if (status != EFI_SUCCESS) {
        root->Close(root);
        return;
    }

    /* Write everything that has not been flushed yet. */
    buf_size = (UINTN)(g_log.total - g_log.last_flushed);
    while (written < g_log.total - g_log.last_flushed) {
        buf_size = g_log.total - g_log.last_flushed - written;
        status = root->Write(root, &buf_size,
                             (VOID *)(g_log.data + g_log.last_flushed + written));
        if (status != EFI_SUCCESS) {
            break;
        }
        written += buf_size;
    }

    root->Flush(root);
    root->Close(root);

    g_log.last_flushed = g_log.total;
}