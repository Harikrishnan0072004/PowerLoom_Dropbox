#include "../../../include/features/diagnostics/log_flash.h"

#if DROPBOX_FLASH_LOG

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include <esp_flash.h>
#include <esp_heap_caps.h>
#include <esp_partition.h>
#include <esp_system.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

#include "../../../include/features/diagnostics/log_buffer.h"
#include "../../../include/platform_api.h"

#define FL_SECTOR_SIZE 4096u
#define FL_SECTOR_HDR 16u
#define FL_TEXT_MAX 140u
#define FL_REC_SIZE 160u
#define FL_RECS_PER_SEC ((FL_SECTOR_SIZE - FL_SECTOR_HDR) / FL_REC_SIZE)
#define FL_SECTOR_MAGIC 0x474F4C53u /* "SLOG" */
#define FL_REC_MAGIC 0x474F4C52u    /* "RLOG" */
#define FL_MIN_BYTES (64u * 1024u)
#define FL_GIVE_UP_AFTER 5
#define FL_SHUTDOWN_WAIT_MS 200u
/* Upper bound on waiting for a keypad scan to finish before a flash op. */
#define FL_SCAN_WAIT_MS 20u
/* The boot scan used to do two partition reads per sector; one read per chunk
 * cuts the per-call cache-flush overhead that dominated boot time. */
#define FL_SCAN_CHUNK (32u * 1024u)

/* packed keeps the record at exactly 160 bytes; aligned(4) keeps both the
 * stack copies and the on-flash offsets valid for esp_partition_write. */
typedef struct __attribute__((packed, aligned(4))) {
	uint32_t magic;
	uint32_t seq;
	uint32_t ms;
	uint16_t len;
	uint8_t boot;
	uint8_t flags;
	uint32_t crc;
	char text[FL_TEXT_MAX];
} flash_rec_t;

typedef struct __attribute__((packed, aligned(4))) {
	uint32_t magic;
	uint32_t gen;
	uint32_t boot;
	uint32_t crc;
} flash_sector_t;

typedef char flash_rec_size_check[(sizeof(flash_rec_t) == FL_REC_SIZE) ? 1
								       : -1];

static const esp_partition_t *fl_part;
static uint8_t *fl_buf;
static char fl_lines[4096];
static uint32_t *fl_sec_min;
static uint32_t fl_capacity;
static uint32_t fl_sectors;
static uint32_t fl_first;
static uint32_t fl_last;
static uint32_t fl_gen;
static uint32_t fl_append_sector;
static uint32_t fl_append_slot;
static uint32_t fl_boot;
static uint32_t fl_cursor;
static uint32_t fl_scan_ms;
static uint8_t fl_fail_count;
static bool fl_erase_pending;
static bool fl_ready;
static bool fl_shutting_down;
static SemaphoreHandle_t fl_mux;
/* Held for the duration of every internal-flash erase/write/read. Guarded by
 * fl_mux as well, so the order is always fl_mux -> fl_scan_mux. */
static SemaphoreHandle_t fl_scan_mux;
static TaskHandle_t fl_task;

/* A reset in progress must never hang the chip: if another context still
 * holds the ring, give up on the tail and let the reset through. */
static bool fl_lock(void)
{
	const TickType_t wait = fl_shutting_down
				    ? pdMS_TO_TICKS(FL_SHUTDOWN_WAIT_MS)
				    : portMAX_DELAY;
	return xSemaphoreTake(fl_mux, wait) == pdTRUE;
}

static void fl_unlock(void)
{
	xSemaphoreGive(fl_mux);
}

bool flash_log_scan_lock(void)
{
	if (fl_scan_mux == NULL)
		return true;
	return xSemaphoreTake(fl_scan_mux, 0) == pdTRUE;
}

void flash_log_scan_unlock(void)
{
	if (fl_scan_mux != NULL)
		xSemaphoreGive(fl_scan_mux);
}

/* Internal-flash window used by the writer. Bounded so a misbehaving reader
 * cannot stall the log task; the caller drops the attempt and retries. */
static bool fl_flash_begin(void)
{
	if (fl_scan_mux == NULL)
		return true;
	return xSemaphoreTake(fl_scan_mux, pdMS_TO_TICKS(FL_SCAN_WAIT_MS)) ==
	       pdTRUE;
}

static void fl_flash_end(void)
{
	if (fl_scan_mux != NULL)
		xSemaphoreGive(fl_scan_mux);
}

static uint32_t fl_crc(const void *data, size_t length)
{
	const uint8_t *bytes = (const uint8_t *)data;
	uint32_t hash = 2166136261u;
	for (size_t i = 0; i < length; i++) {
		hash ^= bytes[i];
		hash *= 16777619u;
	}
	return hash;
}

static bool fl_rec_valid(const flash_rec_t *rec)
{
	if (rec->magic != FL_REC_MAGIC)
		return false;
	flash_rec_t copy = *rec;
	copy.crc = 0;
	return rec->crc == fl_crc(&copy, sizeof copy);
}

static bool fl_sector_valid(const flash_sector_t *hdr)
{
	if (hdr->magic != FL_SECTOR_MAGIC)
		return false;
	flash_sector_t copy = *hdr;
	copy.crc = 0;
	return hdr->crc == fl_crc(&copy, offsetof(flash_sector_t, crc));
}

static void fl_compute_first(void)
{
	uint32_t first = 0;
	for (uint32_t s = 0; s < fl_sectors; s++) {
		const uint32_t sector_min = fl_sec_min[s];
		if (sector_min != 0 && (first == 0 || sector_min < first))
			first = sector_min;
	}
	fl_first = first != 0 ? first : (fl_last != 0 ? fl_last + 1 : 0);
}

static void fl_scan(uint8_t *buf, uint32_t chunk)
{
	uint32_t best_gen = 0;
	uint32_t best_sector = 0;
	int best_last = -1;
	bool have_sector = false;
	uint32_t max_boot = 0;
	bool have_seq = false;

	fl_first = 0;
	fl_last = 0;
	fl_gen = 0;

	const uint32_t per_chunk = chunk / FL_SECTOR_SIZE;

	for (uint32_t first = 0; first < fl_sectors; first += per_chunk) {
		uint32_t count = fl_sectors - first;
		if (count > per_chunk)
			count = per_chunk;
		if (esp_partition_read(fl_part, first * FL_SECTOR_SIZE, buf,
				       count * FL_SECTOR_SIZE) != ESP_OK)
			continue;

		for (uint32_t k = 0; k < count; k++) {
			const uint32_t s = first + k;
			const uint8_t *sector = buf + k * FL_SECTOR_SIZE;
			const flash_sector_t *hdr =
			    (const flash_sector_t *)sector;
			fl_sec_min[s] = 0;
			if (!fl_sector_valid(hdr))
				continue;

			int last_written = -1;
			uint32_t min_seq = 0;
			uint32_t max_seq = 0;
			for (uint32_t i = 0; i < FL_RECS_PER_SEC; i++) {
				const flash_rec_t *rec = (const flash_rec_t *)(
				    sector + FL_SECTOR_HDR + i * FL_REC_SIZE);
				const uint8_t *bytes = (const uint8_t *)rec;
				bool blank = true;
				for (uint32_t b = 0; b < FL_REC_SIZE; b++) {
					if (bytes[b] != 0xFF) {
						blank = false;
						break;
					}
				}
				if (blank)
					continue;
				/* Programmed but invalid (power cut mid-write):
				 * skip it, but remember not to reuse the slot. */
				last_written = (int)i;
				if (!fl_rec_valid(rec))
					continue;
				if (min_seq == 0 || rec->seq < min_seq)
					min_seq = rec->seq;
				if (rec->seq > max_seq)
					max_seq = rec->seq;
				if (rec->boot > max_boot)
					max_boot = rec->boot;
			}

			fl_sec_min[s] = min_seq;
			if (min_seq != 0) {
				if (!have_seq || min_seq < fl_first)
					fl_first = min_seq;
				if (!have_seq || max_seq > fl_last)
					fl_last = max_seq;
				have_seq = true;
			}
			if (!have_sector || hdr->gen >= best_gen) {
				best_gen = hdr->gen;
				best_sector = s;
				best_last = last_written;
				have_sector = true;
			}
		}
	}

	if (!have_sector) {
		fl_append_sector = 0;
		fl_append_slot = 0;
		fl_erase_pending = true;
		fl_boot = 1;
		return;
	}

	fl_gen = best_gen;
	fl_append_sector = best_sector;
	fl_append_slot = best_last < 0 ? 0 : (uint32_t)best_last + 1;
	if (fl_append_slot >= FL_RECS_PER_SEC) {
		fl_append_sector = (best_sector + 1) % fl_sectors;
		fl_append_slot = 0;
		fl_erase_pending = true;
	} else {
		fl_erase_pending = false;
	}
	fl_boot = (max_boot + 1) & 0xFF;
	if (fl_boot == 0)
		fl_boot = 1;
}

static bool fl_erase_sector(uint32_t sector)
{
	const uint32_t base = sector * FL_SECTOR_SIZE;
	if (!fl_flash_begin())
		return false;

	flash_sector_t hdr;
	memset(&hdr, 0, sizeof hdr);
	hdr.magic = FL_SECTOR_MAGIC;
	hdr.gen = fl_gen + 1;
	hdr.boot = fl_boot & 0xFF;
	hdr.crc = fl_crc(&hdr, offsetof(flash_sector_t, crc));

	/* Erase and header form one window: a scan between them would hit a
	 * sector with no valid header. */
	bool ok = esp_partition_erase_range(fl_part, base, FL_SECTOR_SIZE) ==
			  ESP_OK &&
		  esp_partition_write(fl_part, base, &hdr, sizeof hdr) == ESP_OK;
	fl_flash_end();
	if (!ok)
		return false;

	fl_gen = hdr.gen;
	fl_sec_min[sector] = 0;
	return true;
}

static bool fl_append(uint32_t seq, const char *text, size_t length)
{
	if (!fl_ready)
		return false;
	if (seq <= fl_last)
		return true;

	if (fl_erase_pending) {
		if (!fl_erase_sector(fl_append_sector))
			return false;
		fl_erase_pending = false;
		fl_compute_first();
	}
	if (fl_append_slot >= FL_RECS_PER_SEC) {
		const uint32_t next = (fl_append_sector + 1) % fl_sectors;
		if (!fl_erase_sector(next))
			return false;
		fl_append_sector = next;
		fl_append_slot = 0;
		fl_compute_first();
	}

	flash_rec_t rec;
	memset(&rec, 0, sizeof rec);
	rec.magic = FL_REC_MAGIC;
	rec.seq = seq;
	rec.ms = platform_millis();
	rec.boot = fl_boot & 0xFF;
	if (length >= FL_TEXT_MAX)
		length = FL_TEXT_MAX - 1;
	memcpy(rec.text, text, length);
	rec.len = (uint16_t)length;
	rec.crc = fl_crc(&rec, sizeof rec);

	const uint32_t offset = fl_append_sector * FL_SECTOR_SIZE + FL_SECTOR_HDR +
				fl_append_slot * FL_REC_SIZE;
	if (!fl_flash_begin())
		return false;
	const bool written =
	    esp_partition_write(fl_part, offset, &rec, sizeof rec) == ESP_OK;
	fl_flash_end();
	if (!written)
		return false;

	if (fl_sec_min[fl_append_sector] == 0)
		fl_sec_min[fl_append_sector] = seq;
	if (fl_first == 0 || seq < fl_first)
		fl_first = seq;
	fl_last = seq;
	fl_append_slot++;
	return true;
}

/* Copies the pending RAM lines into flash and advances the cursor. Returns
 * false only when a flash operation failed (the caller retries). */
static bool fl_flush_once(void)
{
	const uint32_t next = log_buffer_next_seq();
	if (next <= fl_cursor + 1)
		return true;

	uint32_t read_next = fl_cursor;
	const size_t bytes =
	    log_buffer_read(fl_cursor, fl_lines, sizeof fl_lines, &read_next);
	if (bytes == 0 || read_next <= fl_cursor)
		return true;

	uint32_t lines = 0;
	for (size_t i = 0; i < bytes; i++) {
		if (fl_lines[i] == '\n')
			lines++;
	}
	uint32_t seq = read_next - lines;

	size_t pos = 0;
	bool ok = true;
	while (pos < bytes) {
		size_t end = pos;
		while (end < bytes && fl_lines[end] != '\n')
			end++;
		if (end > pos) {
			if (!fl_lock()) {
				ok = false;
				break;
			}
			if (!fl_append(seq, fl_lines + pos, end - pos))
				ok = false;
			fl_unlock();
			if (!ok)
				break;
		}
		seq++;
		pos = end + 1;
	}
	if (ok)
		fl_cursor = read_next;
	return ok;
}

/* Drain everything the RAM ring still holds. Bounded so a shutdown cannot
 * spin: 8 x 4 KB covers several seconds of logging. */
static void fl_flush_pending(void)
{
	for (int i = 0; i < 8; i++) {
		const uint32_t before = fl_cursor;
		if (!fl_flush_once())
			break;
		if (fl_cursor == before)
			break;
	}
}

/* Wakes the flush task as soon as a fault-looking line is logged. */
static void fl_request_flush(void)
{
	if (fl_task != NULL)
		xTaskNotifyGive(fl_task);
}

/* Runs on esp_restart() (OTA reboot, deliberate restart). Panics bypass the
 * shutdown handlers and print straight to the ROM UART, so neither this nor
 * the ring ever sees the dump; the lines leading up to it are what flash
 * keeps. A power cut stores whatever an earlier flush already wrote. */
static void fl_shutdown_handler(void)
{
	if (!fl_ready)
		return;
	fl_shutting_down = true;
	fl_flush_pending();
}

static void fl_task_fn(void *)
{
	for (;;) {
		/* Timeout, or immediately when a fault line was logged. */
		ulTaskNotifyTake(pdTRUE,
				 pdMS_TO_TICKS(DROPBOX_FLASH_LOG_FLUSH_MS));
		if (!log_buffer_ready())
			continue;
		if (fl_flush_once()) {
			fl_fail_count = 0;
			continue;
		}
		if (++fl_fail_count >= FL_GIVE_UP_AFTER) {
			fl_fail_count = 0;
			fl_cursor = log_buffer_next_seq() - 1;
		}
	}
}

uint32_t flash_log_init(void)
{
	if (fl_ready)
		return fl_last;

	fl_part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
					   ESP_PARTITION_SUBTYPE_ANY, "littlefs");
	if (fl_part == NULL)
		fl_part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
						   ESP_PARTITION_SUBTYPE_ANY,
						   "spiffs");
	if (fl_part == NULL)
		fl_part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
						   ESP_PARTITION_SUBTYPE_ANY,
						   "ffat");
	if (fl_part == NULL)
		return 0;

	uint32_t capacity = fl_part->size;
	const uint32_t want = (uint32_t)DROPBOX_FLASH_LOG_KB * 1024u;
	if (capacity > want)
		capacity = want;
	capacity &= ~(FL_SECTOR_SIZE - 1);
	if (capacity < FL_MIN_BYTES)
		return 0;

	/* A partition table for a bigger chip (e.g. 16 MB table on an 8 MB
	 * module) must not look usable: writes past the chip always fail. */
	uint32_t chip_size = 0;
	if (esp_flash_get_size(NULL, &chip_size) != ESP_OK || chip_size == 0 ||
	    fl_part->address + capacity > chip_size)
		return 0;

	fl_sectors = capacity / FL_SECTOR_SIZE;
	fl_buf = (uint8_t *)heap_caps_malloc(FL_SECTOR_SIZE,
					     MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
	fl_sec_min = (uint32_t *)calloc(fl_sectors, sizeof(uint32_t));
	fl_mux = xSemaphoreCreateMutex();
	fl_scan_mux = xSemaphoreCreateMutex();
	if (fl_buf == NULL || fl_sec_min == NULL || fl_mux == NULL ||
	    fl_scan_mux == NULL) {
		free(fl_buf);
		free(fl_sec_min);
		if (fl_mux != NULL)
			vSemaphoreDelete(fl_mux);
		if (fl_scan_mux != NULL)
			vSemaphoreDelete(fl_scan_mux);
		fl_buf = NULL;
		fl_sec_min = NULL;
		fl_mux = NULL;
		fl_scan_mux = NULL;
		return 0;
	}

	fl_capacity = capacity;
	uint8_t *scan_buf = (uint8_t *)heap_caps_malloc(
	    FL_SCAN_CHUNK, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
	uint32_t scan_chunk = FL_SCAN_CHUNK;
	if (scan_buf == NULL) {
		scan_buf = fl_buf;
		scan_chunk = FL_SECTOR_SIZE;
	}
	const uint32_t scan_start = platform_millis();
	fl_scan(scan_buf, scan_chunk);
	fl_scan_ms = platform_millis() - scan_start;
	if (scan_buf != fl_buf)
		free(scan_buf);
	fl_cursor = fl_last;
	fl_ready = true;
	return fl_last;
}

bool flash_log_start(void)
{
	if (!fl_ready)
		return false;
	if (fl_task != NULL)
		return true;
	if (xTaskCreatePinnedToCore(fl_task_fn, "log_flash", 4096, NULL, 1,
				    &fl_task, 0) != pdPASS)
		return false;
	/* Safe to log here: setup() has already seeded the ring. */
	platform_log("[LOG] flash scan %lu ms\n", (unsigned long)fl_scan_ms);
	log_buffer_set_urgent_handler(fl_request_flush);
	if (esp_register_shutdown_handler(fl_shutdown_handler) != ESP_OK)
		platform_log("[LOG] Shutdown flush not registered\n");
	return true;
}

bool flash_log_ready(void)
{
	return fl_ready;
}

uint32_t flash_log_first_seq(void)
{
	return fl_ready ? fl_first : 0;
}

uint32_t flash_log_last_seq(void)
{
	return fl_ready ? fl_last : 0;
}

uint32_t flash_log_boot_number(void)
{
	return fl_boot;
}

uint32_t flash_log_capacity_bytes(void)
{
	return fl_capacity;
}

size_t flash_log_read(uint32_t since, char *out, size_t max, uint32_t *next_out)
{
	if (next_out != NULL)
		*next_out = since;
	if (!fl_ready || out == NULL || max < 2)
		return 0;
	if (!fl_lock())
		return 0;

	size_t used = 0;
	if (fl_last == 0 || since > fl_last) {
		out[0] = '\0';
		fl_unlock();
		return 0;
	}
	if (since < fl_first)
		since = fl_first;

	while (since <= fl_last && used + 2 < max) {
		uint32_t sector = UINT32_MAX;
		uint32_t best = 0;
		for (uint32_t s = 0; s < fl_sectors; s++) {
			const uint32_t sector_min = fl_sec_min[s];
			if (sector_min == 0 || sector_min > since)
				continue;
			if (sector == UINT32_MAX || sector_min > best) {
				best = sector_min;
				sector = s;
			}
		}
		if (sector == UINT32_MAX) {
			/* Sequence gap: jump to the oldest stored line after it. */
			uint32_t jump = 0;
			for (uint32_t s = 0; s < fl_sectors; s++) {
				const uint32_t sector_min = fl_sec_min[s];
				if (sector_min > since &&
				    (jump == 0 || sector_min < jump))
					jump = sector_min;
			}
			if (jump == 0)
				break;
			since = jump;
			continue;
		}

		const uint32_t base = sector * FL_SECTOR_SIZE + FL_SECTOR_HDR;
		if (!fl_flash_begin())
			break;
		const esp_err_t read_err =
		    esp_partition_read(fl_part, base, fl_buf,
				       FL_RECS_PER_SEC * FL_REC_SIZE);
		fl_flash_end();
		if (read_err != ESP_OK)
			break;

		bool progress = false;
		for (uint32_t i = 0; i < FL_RECS_PER_SEC; i++) {
			const flash_rec_t *rec =
			    (const flash_rec_t *)(fl_buf + i * FL_REC_SIZE);
			if (!fl_rec_valid(rec) || rec->seq < since)
				continue;
			size_t length = 0;
			while (length < FL_TEXT_MAX && rec->text[length] != '\0')
				length++;
			if (used + length + 1 >= max)
				goto done;
			memcpy(out + used, rec->text, length);
			used += length;
			out[used++] = '\n';
			since = rec->seq + 1;
			progress = true;
		}
		if (!progress) {
			uint32_t jump = 0;
			for (uint32_t s = 0; s < fl_sectors; s++) {
				const uint32_t sector_min = fl_sec_min[s];
				if (sector_min > since &&
				    (jump == 0 || sector_min < jump))
					jump = sector_min;
			}
			if (jump == 0)
				break;
			since = jump;
		}
	}

done:
	out[used] = '\0';
	if (next_out != NULL)
		*next_out = since;
	fl_unlock();
	return used;
}

#endif
