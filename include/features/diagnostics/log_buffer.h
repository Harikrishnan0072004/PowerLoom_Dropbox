#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Line ring behind the web /logs page. Uses PSRAM when the build enables it
 * and a small internal-RAM ring otherwise. Volatile: a reset empties it. */
#ifndef DROPBOX_WEB_LOG
#define DROPBOX_WEB_LOG 1
#endif
#ifndef DROPBOX_LOG_RING_KB
#define DROPBOX_LOG_RING_KB 1024
#endif
/* 128 records (~21 KB) instead of 64: the flasher drains every 200 ms, and a
 * burst bigger than the ring would roll over lines it has not copied yet. */
#ifndef DROPBOX_LOG_RING_FALLBACK
#define DROPBOX_LOG_RING_FALLBACK 128
#endif

/* Allocates the ring. Safe to call more than once; logging before this only
 * reaches Serial. */
bool log_buffer_init(void);
bool log_buffer_ready(void);

/* Appends text, splitting it into lines. A trailing partial line is kept
 * until the next call completes it. Each stored line gets a "[millis] "
 * prefix. Safe to call from any task. */
void log_buffer_write(const char *text);
void log_buffer_write_n(const char *text, size_t length);

/* Hook fired right after a line that looks like a fault was stored, so the
 * flash log can copy it out without waiting for its periodic flush. Called
 * outside the ring lock, from the logging task; must not block. */
typedef void (*log_urgent_handler_t)(void);
void log_buffer_set_urgent_handler(log_urgent_handler_t handler);

/* Continues the ring after last_seq so web cursors and the flash log stay in
 * one sequence across reboots. Call once after log_buffer_init(), before any
 * line is logged. */
void log_buffer_seed(uint32_t last_seq);

/* Oldest sequence still stored / sequence the next line will receive. */
uint32_t log_buffer_first_seq(void);
uint32_t log_buffer_next_seq(void);

/* Copies lines with sequence >= since, oldest first, into out (NUL added).
 * Older lines that were overwritten are skipped. *next_out receives the
 * sequence to poll from on the next call. Returns bytes written. */
size_t log_buffer_read(uint32_t since, char *out, size_t max,
		       uint32_t *next_out);

#ifdef __cplusplus
}
#endif
