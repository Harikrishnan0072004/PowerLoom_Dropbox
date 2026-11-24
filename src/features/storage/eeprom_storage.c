#include "../../../include/features/storage/storage_api.h"
#include "../../../include/features/storage/design_store.h"
#include "../../../include/features/storage/service_settings.h"
#include "../../../include/platform_api.h"

#include <stddef.h>
#include <string.h>

#if DROPBOX_FEATURE_RUNSTATE_EEPROM
/* v2: records carry the coil register and the box-change pending flag. */
static const uint32_t run_state_magic = 0x54524E32UL;
static const uint32_t run_state_slot_count =
    (EEPROM_TOTAL_BYTES / EEPROM_PAGE_BYTES) - 1;
static const uint16_t run_state_test_addr =
    run_state_slot_count * EEPROM_PAGE_BYTES;

static uint32_t run_state_next_slot = 0;
static uint32_t run_state_next_seq = 1;

/* Coil state mirrored into every record; the edge handler updates it. */
static bool run_state_pending_box = false;
static uint8_t run_state_box = 0;
static uint8_t run_state_prev_box = 0;
#endif

#if DROPBOX_FEATURE_DESIGN_STORAGE && !DROPBOX_DESIGN_STORE_NVS
static uint32_t design_storage_checksum(const DesignStorage *stored)
{
	const uint8_t *bytes = (const uint8_t *)stored;
	uint32_t hash = 2166136261UL;
	for (size_t i = 0; i < offsetof(DesignStorage, checksum); i++) {
		hash ^= bytes[i];
		hash *= 16777619UL;
	}
	return hash;
}
#endif

#if DROPBOX_FEATURE_RUNSTATE_EEPROM
static bool eeprom_write_page(uint16_t address, const uint8_t *data,
			      uint8_t length)
{
	platform_i2c_begin_transmission(EEPROM_I2C_ADDR);
	platform_i2c_write((uint8_t)(address >> 8));
	platform_i2c_write((uint8_t)(address & 0xFF));
	platform_i2c_write_bytes(data, length);
	if (platform_i2c_end_transmission(true) != 0)
		return false;
	platform_delay(5);
	return true;
}

static bool eeprom_read_bytes(uint16_t address, uint8_t *data, uint8_t length)
{
	platform_i2c_begin_transmission(EEPROM_I2C_ADDR);
	platform_i2c_write((uint8_t)(address >> 8));
	platform_i2c_write((uint8_t)(address & 0xFF));
	if (platform_i2c_end_transmission(false) != 0)
		return false;
	if (platform_i2c_request_from(EEPROM_I2C_ADDR, length) != length)
		return false;
	for (uint8_t i = 0; i < length; i++)
		data[i] = platform_i2c_read();
	return true;
}

static uint32_t runstate_checksum(const RunStateRecord *record)
{
	const uint8_t *bytes = (const uint8_t *)record;
	uint32_t hash = 2166136261UL;
	for (size_t i = 0; i < offsetof(RunStateRecord, checksum); i++) {
		hash ^= bytes[i];
		hash *= 16777619UL;
	}
	return hash;
}
#endif

#if DROPBOX_FEATURE_DESIGN_STORAGE

#if DROPBOX_DESIGN_STORE_NVS
/* Designs live in NVS blobs, so the board EEPROM image holds settings only. */
const size_t design_storage_bytes = 0;

bool design_save_flash(void)
{
	if (!design_store_save(DESIGN_STORE_ACTIVE_SLOT, NULL, design_spec,
			       spec_count)) {
		platform_log_line("[DESIGN] save failed");
		return false;
	}
	/* A newly stored design is the one the machine must boot with. */
	service_settings_set_design_source(DESIGN_SOURCE_USER);
	platform_log("[DESIGN] saved (%d blocks, %d picks)\n", spec_count,
		     design_total_picks());
	return true;
}

bool design_load_flash(void)
{
	int count = 0;
	if (!design_store_load(DESIGN_STORE_ACTIVE_SLOT, NULL, 0, design_spec,
			       MAX_BLOCKS, &count)) {
		if (design_store_exists(DESIGN_STORE_ACTIVE_SLOT))
			platform_log("[DESIGN] saved record invalid/unsupported; "
				     "v%d is required\n",
				     DESIGN_RECORD_VERSION);
		else
			platform_log("[DESIGN] no saved v%d record found\n",
				     DESIGN_RECORD_VERSION);
		return false;
	}
	spec_count = count;
	platform_log("[DESIGN] loaded v%d record (%d blocks)\n",
		     DESIGN_RECORD_VERSION, count);
	return true;
}

#else

const size_t design_storage_bytes = sizeof(DesignStorage);

/* The full record does not fit on the RP2040's 2 KB main stack, and save
 * and load both run on the loop thread, so they share one static buffer. */
static DesignStorage design_record;

bool design_save_flash(void)
{
	DesignStorage *stored = &design_record;
	memset(stored, 0, sizeof(*stored));
	stored->magic = DESIGN_STORAGE_MAGIC;
	stored->version = DESIGN_STORAGE_VERSION;
	stored->count = (uint16_t)spec_count;
	for (int i = 0; i < spec_count; i++) {
		pattern_block_from_packed(&stored->blocks[i], &design_spec[i]);
	}
	stored->checksum = design_storage_checksum(stored);

	board_storage_write(0, stored, sizeof(*stored));
	if (!board_storage_commit()) {
		platform_log_line("[FLASH] Save failed");
		return false;
	}
	/* A newly stored design is the one the machine must boot with. */
	service_settings_set_design_source(DESIGN_SOURCE_USER);
	platform_log("[FLASH] Design saved (%d blocks, %d picks)\n", spec_count,
		     design_total_picks());
	return true;
}

bool design_load_flash(void)
{
	DesignStorage *stored = &design_record;
	memset(stored, 0, sizeof(*stored));
	board_storage_read(0, stored, sizeof(*stored));

	if (stored->magic != DESIGN_STORAGE_MAGIC ||
	    stored->version != DESIGN_STORAGE_VERSION || stored->count == 0 ||
	    stored->count > MAX_BLOCKS ||
	    stored->checksum != design_storage_checksum(stored)) {
		return false;
	}

	int total = 0;
	for (int i = 0; i < stored->count; i++) {
		if (stored->blocks[i].box < 1 || stored->blocks[i].box > 4 ||
		    stored->blocks[i].picks <= 0 ||
		    stored->blocks[i].picks > MAX_PICKS_PER_BLOCK) {
			return false;
		}
		total += stored->blocks[i].picks;
		if (total > MAX_PICKS_TOTAL)
			return false;
	}

	spec_count = stored->count;
	for (int i = 0; i < spec_count; i++) {
		packed_block_from_pattern(&design_spec[i], &stored->blocks[i]);
	}

	platform_log("[FLASH] Design loaded (%d blocks, %d picks)\n",
		     spec_count, design_total_picks());
	return true;
}
#endif /* !DROPBOX_DESIGN_STORE_NVS */
#endif

#if DROPBOX_FEATURE_RUNSTATE_EEPROM
bool run_state_dirty = false;
static uint8_t eeprom_consecutive_failures = 0;
#define EEPROM_MAX_CONSECUTIVE_FAILURES 5

void mark_run_state_dirty(void)
{
	run_state_dirty = true;
}

void runstate_set_coil_state(bool pending, uint8_t box_set, uint8_t prev_box)
{
	run_state_pending_box = pending;
	run_state_box = box_set;
	run_state_prev_box = prev_box;
}

EepromSelfTestResult eeprom_self_test(void)
{
	const uint8_t pattern[8] = {0xA5, 0x5A, 0x3C, 0xC3,
				    0x00, 0xFF, 0x11, 0xEE};
	uint8_t readback[8] = {0};

if (!eeprom_write_page(run_state_test_addr, pattern, sizeof(pattern))) {
    platform_log_line("[EEPROM] self-test FAILED: no ACK -- check wiring/address");
    return EEPROM_SELF_TEST_WRITE_FAILED;
}

if (!eeprom_read_bytes(run_state_test_addr, readback, sizeof(readback))) {
    platform_log_line("[EEPROM] self-test FAILED: read-back error");
    return EEPROM_SELF_TEST_READ_FAILED;
}

if (memcmp(pattern, readback, sizeof(pattern)) != 0) {
    platform_log_line("[EEPROM] self-test FAILED: data mismatch -- is WP tied high?");
    return EEPROM_SELF_TEST_READ_FAILED;
}

platform_log_line("[EEPROM] self-test OK (24C32 present, writable)");
return EEPROM_SELF_TEST_OK;
}

bool runstate_save(void)
{
	if (eeprom_consecutive_failures >= EEPROM_MAX_CONSECUTIVE_FAILURES) {
		run_state_dirty = false;
		return false;
	}

	RunStateRecord record;
	record.magic = run_state_magic;
	record.seq = run_state_next_seq;
	record.pick_index = current_pick_index;
	record.picks_woven = picks_woven;
	record.state = (uint8_t)machine_state;
	record.flags = run_state_pending_box ? RUN_STATE_FLAG_BOX_PENDING : 0;
	record.box_set = run_state_box;
	record.prev_box = run_state_prev_box;
	record.checksum = runstate_checksum(&record);

	const uint16_t address =
	    (uint16_t)(run_state_next_slot * EEPROM_PAGE_BYTES);
	if (!eeprom_write_page(address, (const uint8_t *)&record,
			       sizeof(record))) {
		eeprom_consecutive_failures++;
		platform_log_line("[EEPROM] run-state save FAILED (I2C error)");
		if (eeprom_consecutive_failures >= EEPROM_MAX_CONSECUTIVE_FAILURES) {
			platform_log_line("[EEPROM] too many failures, giving up");
			run_state_dirty = false;
		}
		return false;
	}
	eeprom_consecutive_failures = 0;
	run_state_next_seq++;
	run_state_next_slot = (run_state_next_slot + 1) % run_state_slot_count;
	return true;
}

RunStateLoadResult runstate_load_latest(RunStateInfo *info)
{
    RunStateRecord best = {0};
    bool have_best = false;
    bool read_failed = false;
    uint32_t best_slot = 0;

    if (info != NULL) {
        info->pending_box_change = false;
        info->box_set = 0;
        info->prev_box = 0;
    }

    for (uint32_t slot = 0; slot < run_state_slot_count; slot++) {
        RunStateRecord record;
        if (!eeprom_read_bytes((uint16_t)(slot * EEPROM_PAGE_BYTES),
                       (uint8_t *)&record, sizeof(record))) {
            read_failed = true;
            continue;
        }

        if (record.magic != run_state_magic)
            continue;
        if (record.checksum != runstate_checksum(&record))
            continue;
        if (!have_best || record.seq > best.seq) {
            best = record;
            have_best = true;
            best_slot = slot;
        }
    }

    if (read_failed) {
        platform_log_line("[EEPROM] run-state read FAILED (I2C error)");
        return RUNSTATE_LOAD_READ_FAILED;
    }

    if (!have_best) {
        platform_log_line(
            "[EEPROM] no valid run-state record found; starting fresh");
        run_state_next_slot = 0;
        run_state_next_seq = 1;
        run_state_pending_box = false;
        run_state_box = 0;
        run_state_prev_box = 0;
        return RUNSTATE_LOAD_NO_RECORD;
    }

    current_pick_index = best.pick_index;
    picks_woven = best.picks_woven;
    run_state_next_slot = (best_slot + 1) % run_state_slot_count;
    run_state_next_seq = best.seq + 1;
    run_state_pending_box =
        (best.flags & RUN_STATE_FLAG_BOX_PENDING) != 0;
    run_state_box = best.box_set;
    run_state_prev_box = best.prev_box;
    if (info != NULL) {
        info->pending_box_change = run_state_pending_box;
        info->box_set = best.box_set;
        info->prev_box = best.prev_box;
    }
    platform_log(
        "[EEPROM] resumed at pick %d, %ld woven, BOX %d%s "
        "(slot %lu, seq %lu)\n",
        current_pick_index + 1, picks_woven, (int)best.box_set,
        run_state_pending_box ? " [box change pending]" : "",
        (unsigned long)best_slot, (unsigned long)best.seq);
    return RUNSTATE_LOAD_FOUND;
}
#endif
