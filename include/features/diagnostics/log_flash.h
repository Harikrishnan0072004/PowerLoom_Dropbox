#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "../../feature_macros.h"

/* Durable panel log: an append-only ring in a spare data partition, so the
 * web log survives a power reset. S3 only for now; every other target keeps
 * the volatile RAM ring. */
#ifndef DROPBOX_FLASH_LOG
#if defined(ARDUINO_ARCH_ESP32) &&                                             \
    (defined(ARDUINO_ESP32S3_DEV) || defined(CONFIG_IDF_TARGET_ESP32S3) ||     \
     defined(DROPBOX_BOARD_ESP32_S3))
#define DROPBOX_FLASH_LOG 1
#else
#define DROPBOX_FLASH_LOG 0
#endif
#endif

#ifndef DROPBOX_FLASH_LOG_KB
#define DROPBOX_FLASH_LOG_KB 3904
#endif

/* How often the background task copies new RAM lines into flash. */
#ifndef DROPBOX_FLASH_LOG_FLUSH_MS
#define DROPBOX_FLASH_LOG_FLUSH_MS 200
#endif

#ifdef __cplusplus
extern "C" {
#endif

#if DROPBOX_FLASH_LOG
/* Finds the spare partition and recovers the newest stored sequence.
 * Returns the last stored sequence (0 when empty or unavailable). */
uint32_t flash_log_init(void);
/* Starts the background flush task. Call after log_buffer_seed(). */
bool flash_log_start(void);
bool flash_log_ready(void);
uint32_t flash_log_first_seq(void);
uint32_t flash_log_last_seq(void);
uint32_t flash_log_boot_number(void);
uint32_t flash_log_capacity_bytes(void);
/* Copies stored lines with sequence >= since into out (NUL added), oldest
 * first. *next_out receives the sequence to poll from next. */
size_t flash_log_read(uint32_t since, char *out, size_t max,
		      uint32_t *next_out);
/* Serialises a GPIO matrix scan against internal-flash erase/write: a scan
 * that overlaps one resets the chip. The reader never waits -- it skips the
 * poll and retries on the next loop pass. */
bool flash_log_scan_lock(void);
void flash_log_scan_unlock(void);
#else
static inline uint32_t flash_log_init(void)
{
	return 0;
}
static inline bool flash_log_start(void)
{
	return false;
}
static inline bool flash_log_ready(void)
{
	return false;
}
static inline uint32_t flash_log_first_seq(void)
{
	return 0;
}
static inline uint32_t flash_log_last_seq(void)
{
	return 0;
}
static inline uint32_t flash_log_boot_number(void)
{
	return 0;
}
static inline uint32_t flash_log_capacity_bytes(void)
{
	return 0;
}
static inline size_t flash_log_read(uint32_t since, char *out, size_t max,
				    uint32_t *next_out)
{
	(void)since;
	(void)out;
	(void)max;
	if (next_out != NULL)
		*next_out = 0;
	return 0;
}
static inline bool flash_log_scan_lock(void)
{
	return true;
}
static inline void flash_log_scan_unlock(void)
{
}
#endif

#ifdef __cplusplus
}
#endif
