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
#ifndef DROPBOX_LOG_RING_FALLBACK
#define DROPBOX_LOG_RING_FALLBACK 64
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
