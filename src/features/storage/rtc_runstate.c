#include "../../../include/features/storage/storage_api.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#if DROPBOX_FEATURE_RUNSTATE_RTC

/* Record layout (10 bytes, no padding), written whole in one I2C transaction:
 *   [0-1] pick_index    uint16 little-endian (< MAX_PICKS_TOTAL)
 *   [2-5] picks_woven   uint32 little-endian
 *   [6]   box_set (low nibble) | prev_box (high nibble); 0 = unknown
 *   [7]   flags bit 0 | seq bits 1-4 | layout version bits 5-7
 *   [8-9] CRC-16/CCITT over bytes 0-7
 * There is no magic word: the version field, the CRC and the range checks
 * below each reject a different class of stale or damaged record.
 * The DS1307 address pointer wraps into the clock registers past 0x3F, so
 * every access below stays inside 0x08-0x37. */
#define RTC_RECORD_LEN 10
#define RTC_SLOT_COUNT 2
#define RTC_SRAM_FIRST 0x08
#define RTC_SELFTEST_ADDR 0x30
#define RTC_SELFTEST_LEN 8
#define RTC_LAYOUT_VERSION 2
#define RTC_FLAG_BOX_PENDING 0x01
#define RTC_MAX_CONSECUTIVE_FAILURES 5

bool run_state_dirty = false;

static bool pending_box;
static uint8_t mirrored_box;
static uint8_t mirrored_prev_box;
static uint8_t next_seq = 1;
static uint8_t next_slot;
static uint8_t consecutive_failures;

typedef struct {
	uint16_t pick_index;
	uint32_t picks_woven;
	uint8_t seq;
	uint8_t box_set;
	uint8_t prev_box;
	bool pending;
} rtc_record_t;

static uint16_t crc16_ccitt(const uint8_t *data, size_t length)
{
	uint16_t crc = 0xFFFF;
	for (size_t i = 0; i < length; i++) {
		crc ^= (uint16_t)data[i] << 8;
		for (uint8_t bit = 0; bit < 8; bit++) {
			crc = (crc & 0x8000) ? (uint16_t)((crc << 1) ^ 0x1021)
					     : (uint16_t)(crc << 1);
		}
	}
	return crc;
}

static uint8_t clamp_box(int box)
{
	return (box >= 1 && box <= 4) ? (uint8_t)box : 0;
}

static void pack_record(uint8_t out[RTC_RECORD_LEN], const rtc_record_t *r)
{
	const uint16_t index = (r->pick_index < MAX_PICKS_TOTAL)
				   ? r->pick_index
				   : 0;
	out[0] = (uint8_t)(index & 0xFF);
	out[1] = (uint8_t)(index >> 8);
	out[2] = (uint8_t)(r->picks_woven & 0xFF);
	out[3] = (uint8_t)((r->picks_woven >> 8) & 0xFF);
	out[4] = (uint8_t)((r->picks_woven >> 16) & 0xFF);
	out[5] = (uint8_t)((r->picks_woven >> 24) & 0xFF);
	out[6] = (uint8_t)(clamp_box(r->box_set) | (clamp_box(r->prev_box) << 4));
	out[7] = (uint8_t)((r->pending ? RTC_FLAG_BOX_PENDING : 0) |
			   ((r->seq & 0x0F) << 1) |
			   ((RTC_LAYOUT_VERSION & 0x07) << 5));
	const uint16_t crc = crc16_ccitt(out, 8);
	out[8] = (uint8_t)(crc & 0xFF);
	out[9] = (uint8_t)(crc >> 8);
}

static bool unpack_record(const uint8_t in[RTC_RECORD_LEN], rtc_record_t *r)
{
	if (((in[7] >> 5) & 0x07) != RTC_LAYOUT_VERSION)
		return false;

	const uint16_t stored_crc =
	    (uint16_t)(in[8] | ((uint16_t)in[9] << 8));
	if (stored_crc != crc16_ccitt(in, 8))
		return false;

	const uint16_t index = (uint16_t)(in[0] | ((uint16_t)in[1] << 8));
	if (index >= MAX_PICKS_TOTAL)
		return false;

	const uint8_t box = (uint8_t)(in[6] & 0x0F);
	const uint8_t prev = (uint8_t)(in[6] >> 4);
	if (box > 4 || prev > 4)
		return false;

	r->pick_index = index;
	r->picks_woven = (uint32_t)in[2] | ((uint32_t)in[3] << 8) |
			 ((uint32_t)in[4] << 16) | ((uint32_t)in[5] << 24);
	r->box_set = box;
	r->prev_box = prev;
	r->pending = (in[7] & RTC_FLAG_BOX_PENDING) != 0;
	r->seq = (uint8_t)((in[7] >> 1) & 0x0F);
	return true;
}

static bool rtc_write(uint8_t address, const uint8_t *data, size_t length)
{
	platform_i2c_begin_transmission(RTC_I2C_ADDR);
	platform_i2c_write(address);
	platform_i2c_write_bytes(data, length);
	return platform_i2c_end_transmission(true) == 0;
}

static bool rtc_read(uint8_t address, uint8_t *data, size_t length)
{
	platform_i2c_begin_transmission(RTC_I2C_ADDR);
	platform_i2c_write(address);
	if (platform_i2c_end_transmission(false) != 0)
		return false;
	if (platform_i2c_request_from(RTC_I2C_ADDR, length) != length)
		return false;
	for (size_t i = 0; i < length; i++)
		data[i] = (uint8_t)platform_i2c_read();
	return true;
}

static uint8_t slot_address(uint8_t slot)
{
	return (uint8_t)(RTC_SRAM_FIRST + slot * RTC_RECORD_LEN);
}

EepromSelfTestResult eeprom_self_test(void)
{
	static const uint8_t pattern[RTC_SELFTEST_LEN] = {
	    0xA5, 0x5A, 0x3C, 0xC3, 0x00, 0xFF, 0x11, 0xEE};
	uint8_t readback[RTC_SELFTEST_LEN] = {0};

	if (!rtc_write(RTC_SELFTEST_ADDR, pattern, sizeof(pattern))) {
		platform_log_line(
		    "[RTC] SRAM self-test FAILED: no ACK -- check 0x68");
		return EEPROM_SELF_TEST_WRITE_FAILED;
	}
	if (!rtc_read(RTC_SELFTEST_ADDR, readback, sizeof(readback))) {
		platform_log_line("[RTC] SRAM self-test FAILED: read-back error");
		return EEPROM_SELF_TEST_READ_FAILED;
	}
	if (memcmp(pattern, readback, sizeof(pattern)) != 0) {
		platform_log_line("[RTC] SRAM self-test FAILED: data mismatch");
		return EEPROM_SELF_TEST_READ_FAILED;
	}

	uint8_t seconds = 0;
	if (rtc_read(0x00, &seconds, 1) && (seconds & 0x80))
		platform_log_line(
		    "[RTC] clock halted (CH=1) -- time is not set");

	platform_log_line("[RTC] SRAM self-test OK (0x68)");
	return EEPROM_SELF_TEST_OK;
}

void mark_run_state_dirty(void)
{
	run_state_dirty = true;
}

void runstate_set_coil_state(bool pending, uint8_t box_set, uint8_t prev_box)
{
	pending_box = pending;
	mirrored_box = box_set;
	mirrored_prev_box = prev_box;
}

bool runstate_save(void)
{
	if (consecutive_failures >= RTC_MAX_CONSECUTIVE_FAILURES) {
		run_state_dirty = false;
		return false;
	}

	rtc_record_t record;
	record.pick_index = (current_pick_index < 0)
				? 0
				: (uint16_t)current_pick_index;
	record.picks_woven = (picks_woven < 0) ? 0u : (uint32_t)picks_woven;
	record.seq = next_seq;
	record.box_set = mirrored_box;
	record.prev_box = mirrored_prev_box;
	record.pending = pending_box;

	uint8_t buffer[RTC_RECORD_LEN];
	pack_record(buffer, &record);

	if (!rtc_write(slot_address(next_slot), buffer, sizeof(buffer))) {
		consecutive_failures++;
		platform_log_line("[RTC] run-state save FAILED (I2C error)");
		if (consecutive_failures >= RTC_MAX_CONSECUTIVE_FAILURES) {
			platform_log_line("[RTC] too many failures, giving up");
			run_state_dirty = false;
		}
		return false;
	}

	consecutive_failures = 0;
	next_seq = (uint8_t)((next_seq + 1) & 0x0F);
	next_slot = (uint8_t)((next_slot + 1) % RTC_SLOT_COUNT);
	return true;
}

RunStateLoadResult runstate_load_latest(RunStateInfo *info)
{
	rtc_record_t best;
	bool have_best = false;
	bool read_failed = false;
	uint8_t best_slot = 0;

	if (info != NULL) {
		info->pending_box_change = false;
		info->box_set = 0;
		info->prev_box = 0;
	}

	for (uint8_t slot = 0; slot < RTC_SLOT_COUNT; slot++) {
		uint8_t buffer[RTC_RECORD_LEN];
		rtc_record_t record;

		if (!rtc_read(slot_address(slot), buffer, sizeof(buffer))) {
			read_failed = true;
			continue;
		}
		if (!unpack_record(buffer, &record))
			continue;

		if (!have_best) {
			best = record;
			have_best = true;
			best_slot = slot;
			continue;
		}

		const uint8_t distance =
		    (uint8_t)((record.seq - best.seq) & 0x0F);
		if (distance >= 1 && distance <= 8) {
			best = record;
			best_slot = slot;
		}
	}

	if (!have_best) {
		next_seq = 1;
		next_slot = 0;
		pending_box = false;
		mirrored_box = 0;
		mirrored_prev_box = 0;
		if (read_failed) {
			platform_log_line(
			    "[RTC] run-state read FAILED (I2C error)");
			return RUNSTATE_LOAD_READ_FAILED;
		}
		platform_log_line(
		    "[RTC] no valid run-state record; starting fresh");
		return RUNSTATE_LOAD_NO_RECORD;
	}

	current_pick_index = (int)best.pick_index;
	picks_woven = (long)best.picks_woven;
	next_seq = (uint8_t)((best.seq + 1) & 0x0F);
	next_slot = (uint8_t)((best_slot + 1) % RTC_SLOT_COUNT);
	pending_box = best.pending;
	mirrored_box = best.box_set;
	mirrored_prev_box = best.prev_box;
	if (info != NULL) {
		info->pending_box_change = pending_box;
		info->box_set = best.box_set;
		info->prev_box = best.prev_box;
	}
	if (read_failed)
		platform_log_line(
		    "[RTC] one slot unreadable; using the valid copy");
	platform_log("[RTC] resumed at pick %d, %ld woven, BOX %d%s "
		     "(slot %u, seq %u)\n",
		     current_pick_index + 1, picks_woven, (int)best.box_set,
		     pending_box ? " [box change pending]" : "",
		     (unsigned)best_slot, (unsigned)best.seq);
	return RUNSTATE_LOAD_FOUND;
}

#endif
