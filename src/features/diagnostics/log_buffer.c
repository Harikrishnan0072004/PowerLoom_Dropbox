#include "../../../include/features/diagnostics/log_buffer.h"

#include <stdio.h>
#include <string.h>

#include "../../../include/feature_macros.h"

#if defined(ARDUINO_ARCH_ESP32) && DROPBOX_WEB_LOG && DROPBOX_FEATURE_WIFI

#include <esp32-hal-psram.h>
#include <freertos/FreeRTOS.h>

#include "../../../include/platform_api.h"

#define LOG_TEXT_MAX      160

typedef struct {
	uint32_t seq;
	char text[LOG_TEXT_MAX];
} log_record_t;

static log_record_t fallback_ring[DROPBOX_LOG_RING_FALLBACK];
static log_record_t *ring;
static uint32_t ring_count;
static uint32_t next_seq = 1;
static uint32_t ring_seed = 1;
static uint32_t ring_first = 1;
static bool ring_ready;

static char assembly[LOG_TEXT_MAX];
static size_t assembly_len;
static log_urgent_handler_t urgent_handler;

static portMUX_TYPE log_mux = portMUX_INITIALIZER_UNLOCKED;

void log_buffer_set_urgent_handler(log_urgent_handler_t handler)
{
	urgent_handler = handler;
}

bool log_buffer_init(void)
{
	if (ring_ready)
		return true;

	uint32_t slots = (uint32_t)(DROPBOX_LOG_RING_KB * 1024) /
			 (uint32_t)sizeof(log_record_t);
	if (slots < DROPBOX_LOG_RING_FALLBACK)
		slots = DROPBOX_LOG_RING_FALLBACK;

	log_record_t *mem = NULL;
	if (psramFound())
		mem = (log_record_t *)ps_malloc(sizeof(log_record_t) * slots);
	if (mem == NULL) {
		mem = fallback_ring;
		slots = DROPBOX_LOG_RING_FALLBACK;
	}

	portENTER_CRITICAL(&log_mux);
	ring = mem;
	ring_count = slots;
	next_seq = 1;
	ring_seed = 1;
	ring_first = 1;
	assembly_len = 0;
	ring_ready = true;
	portEXIT_CRITICAL(&log_mux);
	return true;
}

void log_buffer_seed(uint32_t last_seq)
{
	if (!ring_ready)
		return;

	portENTER_CRITICAL(&log_mux);
	if (next_seq <= 1) {
		next_seq = last_seq + 1;
		ring_seed = next_seq;
		ring_first = next_seq;
	}
	portEXIT_CRITICAL(&log_mux);
}

bool log_buffer_ready(void)
{
	return ring_ready;
}

/* A match only costs one extra flash flush, so the list errs towards catching
 * too much rather than missing the line before a reset. */
static const char *const fault_markers[] = {
	"ERROR", "FATAL", "FAILED", "failed", "PANIC", "panic'ed",
	"Guru Meditation", "abort()", "assert", "Watchdog", "Backtrace",
};

static bool looks_like_fault(const char *text, size_t length)
{
	for (size_t m = 0; m < sizeof fault_markers / sizeof fault_markers[0];
	     m++) {
		const char *needle = fault_markers[m];
		const size_t n = strlen(needle);
		if (n > length)
			continue;
		for (size_t p = 0; p + n <= length; p++) {
			if (memcmp(text + p, needle, n) == 0)
				return true;
		}
	}
	return false;
}

static bool store_line(const char *text, size_t length)
{
	char line[LOG_TEXT_MAX];
	int prefix = snprintf(line, sizeof line, "[%lu] ",
			      (unsigned long)platform_millis());
	if (prefix < 0)
		prefix = 0;
	if ((size_t)prefix >= sizeof line)
		prefix = (int)sizeof line - 1;

	size_t room = sizeof line - 1 - (size_t)prefix;
	if (length > room)
		length = room;

	if (next_seq - ring_seed >= ring_count)
		ring_first = next_seq - ring_count + 1;

	log_record_t *record = &ring[(next_seq - 1) % ring_count];
	record->seq = next_seq++;
	memcpy(record->text, line, (size_t)prefix);
	memcpy(record->text + prefix, text, length);
	record->text[prefix + length] = '\0';
	return looks_like_fault(text, length);
}

void log_buffer_write_n(const char *text, size_t length)
{
	if (!ring_ready || text == NULL)
		return;

	bool urgent = false;
	portENTER_CRITICAL(&log_mux);
	for (size_t i = 0; i < length; i++) {
		const char c = text[i];
		if (c == '\n') {
			urgent |= store_line(assembly, assembly_len);
			assembly_len = 0;
			continue;
		}
		if (c == '\r')
			continue;
		assembly[assembly_len++] = c;
		if (assembly_len == LOG_TEXT_MAX - 1) {
			urgent |= store_line(assembly, assembly_len);
			assembly_len = 0;
		}
	}
	portEXIT_CRITICAL(&log_mux);

	if (urgent && urgent_handler != NULL)
		urgent_handler();
}

void log_buffer_write(const char *text)
{
	if (text != NULL)
		log_buffer_write_n(text, strlen(text));
}

uint32_t log_buffer_first_seq(void)
{
	if (!ring_ready)
		return 0;

	portENTER_CRITICAL(&log_mux);
	uint32_t first = ring_first;
	portEXIT_CRITICAL(&log_mux);
	return first;
}

uint32_t log_buffer_next_seq(void)
{
	if (!ring_ready)
		return 0;

	portENTER_CRITICAL(&log_mux);
	uint32_t next = next_seq;
	portEXIT_CRITICAL(&log_mux);
	return next;
}

size_t log_buffer_read(uint32_t since, char *out, size_t max,
		       uint32_t *next_out)
{
	if (next_out != NULL)
		*next_out = 0;
	if (!ring_ready || out == NULL || max < 2)
		return 0;

	portENTER_CRITICAL(&log_mux);
	uint32_t next = next_seq;
	if (since < ring_first)
		since = ring_first;

	size_t used = 0;
	while (since < next) {
		const log_record_t *record = &ring[(since - 1) % ring_count];
		size_t length = strlen(record->text);
		if (used + length + 1 >= max)
			break;
		memcpy(out + used, record->text, length);
		used += length;
		out[used++] = '\n';
		since++;
	}
	portEXIT_CRITICAL(&log_mux);

	out[used] = '\0';
	if (next_out != NULL)
		*next_out = since;
	return used;
}

#else

bool log_buffer_init(void)
{
	return false;
}

void log_buffer_seed(uint32_t last_seq)
{
	(void)last_seq;
}

bool log_buffer_ready(void)
{
	return false;
}

void log_buffer_write(const char *text)
{
	(void)text;
}

void log_buffer_write_n(const char *text, size_t length)
{
	(void)text;
	(void)length;
}

void log_buffer_set_urgent_handler(log_urgent_handler_t handler)
{
	(void)handler;
}

uint32_t log_buffer_first_seq(void)
{
	return 0;
}

uint32_t log_buffer_next_seq(void)
{
	return 0;
}

size_t log_buffer_read(uint32_t since, char *out, size_t max,
		       uint32_t *next_out)
{
	(void)since;
	(void)out;
	(void)max;
	if (next_out != NULL)
		*next_out = 0;
	return 0;
}

#endif
