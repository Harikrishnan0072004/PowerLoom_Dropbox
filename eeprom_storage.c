#include "eeprom_storage.h"
#include "platform_api.h"

#include <stddef.h>
#include <string.h>

#if DROPBOX_FEATURE_RUNSTATE_EEPROM
static const uint32_t RUN_STATE_MAGIC = 0x54524E31UL;
static const uint32_t RUN_STATE_SLOT_COUNT =
    (EEPROM_TOTAL_BYTES / EEPROM_PAGE_BYTES) - 1;
static const uint16_t RUN_STATE_TEST_ADDR =
    RUN_STATE_SLOT_COUNT * EEPROM_PAGE_BYTES;

static uint32_t run_state_next_slot = 0;
static uint32_t run_state_next_seq = 1;
#endif

#if DROPBOX_FEATURE_DESIGN_STORAGE
static uint32_t design_storage_checksum(const DesignStorage *stored) {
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
                              uint8_t length) {
  platform_i2c_begin_transmission(EEPROM_I2C_ADDR);
  platform_i2c_write((uint8_t)(address >> 8));
  platform_i2c_write((uint8_t)(address & 0xFF));
  platform_i2c_write_bytes(data, length);
  if (platform_i2c_end_transmission(true) != 0) return false;
  platform_delay(5);
  return true;
}

static bool eeprom_read_bytes(uint16_t address, uint8_t *data,
                              uint8_t length) {
  platform_i2c_begin_transmission(EEPROM_I2C_ADDR);
  platform_i2c_write((uint8_t)(address >> 8));
  platform_i2c_write((uint8_t)(address & 0xFF));
  if (platform_i2c_end_transmission(false) != 0) return false;
  if (platform_i2c_request_from(EEPROM_I2C_ADDR, length) != length)
    return false;
  for (uint8_t i = 0; i < length; i++) data[i] = platform_i2c_read();
  return true;
}

static uint32_t runstate_checksum(const RunStateRecord *record) {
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
const size_t DESIGN_STORAGE_BYTES = sizeof(DesignStorage);

bool design_save_flash(void) {
  DesignStorage stored = {0};
  stored.magic = DESIGN_STORAGE_MAGIC;
  stored.version = DESIGN_STORAGE_VERSION;
  stored.count = (uint16_t)spec_count;
  for (int i = 0; i < spec_count; i++) {
    stored.blocks[i] = design_spec[i];
  }
  stored.checksum = design_storage_checksum(&stored);

  board_storage_write(0, &stored, sizeof(stored));
  if (!board_storage_commit()) {
    platform_log_line("[FLASH] Save failed");
    return false;
  }
  platform_log("[FLASH] Design saved (%d blocks, %d picks)\n",
               spec_count, design_total_picks());
  return true;
}

bool design_load_flash(void) {
  DesignStorage stored = {0};
  board_storage_read(0, &stored, sizeof(stored));

  if (stored.magic != DESIGN_STORAGE_MAGIC ||
      stored.version != DESIGN_STORAGE_VERSION ||
      stored.count == 0 || stored.count > MAX_BLOCKS ||
      stored.checksum != design_storage_checksum(&stored)) {
    return false;
  }

  int total = 0;
  for (int i = 0; i < stored.count; i++) {
    if (stored.blocks[i].box < 1 || stored.blocks[i].box > 4 ||
        stored.blocks[i].picks <= 0 ||
        stored.blocks[i].picks > MAX_PICKS_PER_BLOCK) {
      return false;
    }
    total += stored.blocks[i].picks;
    if (total > MAX_PICKS_TOTAL) return false;
  }

  spec_count = stored.count;
  for (int i = 0; i < spec_count; i++) {
    design_spec[i] = stored.blocks[i];
  }

  platform_log("[FLASH] Design loaded (%d blocks, %d picks)\n",
               spec_count, design_total_picks());
  return true;
}
#endif

#if DROPBOX_FEATURE_RUNSTATE_EEPROM
bool run_state_dirty = false;

void mark_run_state_dirty(void) {
  run_state_dirty = true;
}

bool eeprom_self_test(void) {
  const uint8_t pattern[8] = {
      0xA5, 0x5A, 0x3C, 0xC3, 0x00, 0xFF, 0x11, 0xEE};
  uint8_t readback[8] = {0};

  if (!eeprom_write_page(RUN_STATE_TEST_ADDR, pattern, sizeof(pattern))) {
    platform_log_line("[EEPROM] self-test FAILED: no ACK -- check wiring/address");
    return false;
  }
  if (!eeprom_read_bytes(RUN_STATE_TEST_ADDR, readback, sizeof(readback))) {
    platform_log_line("[EEPROM] self-test FAILED: read-back error");
    return false;
  }
  if (memcmp(pattern, readback, sizeof(pattern)) != 0) {
    platform_log_line("[EEPROM] self-test FAILED: data mismatch -- is WP tied high?");
    return false;
  }
  platform_log_line("[EEPROM] self-test OK (24C32 present, writable)");
  return true;
}

bool runstate_save(void) {
  RunStateRecord record;
  record.magic = RUN_STATE_MAGIC;
  record.seq = run_state_next_seq;
  record.pick_index = current_pick_index;
  record.picks_woven = picks_woven;
  record.state = (uint8_t)machine_state;
  record._pad[0] = record._pad[1] = record._pad[2] = 0;
  record.checksum = runstate_checksum(&record);

  const uint16_t address =
      (uint16_t)(run_state_next_slot * EEPROM_PAGE_BYTES);
  if (!eeprom_write_page(address, (const uint8_t *)&record, sizeof(record))) {
    platform_log_line("[EEPROM] run-state save FAILED (I2C error)");
    return false;
  }
  run_state_next_seq++;
  run_state_next_slot = (run_state_next_slot + 1) % RUN_STATE_SLOT_COUNT;
  return true;
}

bool runstate_load_latest(void) {
  RunStateRecord best = {0};
  bool have_best = false;
  uint32_t best_slot = 0;

  for (uint32_t slot = 0; slot < RUN_STATE_SLOT_COUNT; slot++) {
    RunStateRecord record;
    if (!eeprom_read_bytes((uint16_t)(slot * EEPROM_PAGE_BYTES),
                           (uint8_t *)&record, sizeof(record))) {
      continue;
    }
    if (record.magic != RUN_STATE_MAGIC) continue;
    if (record.checksum != runstate_checksum(&record)) continue;
    if (!have_best || record.seq > best.seq) {
      best = record;
      have_best = true;
      best_slot = slot;
    }
  }

  if (!have_best) {
    platform_log_line("[EEPROM] no valid run-state record found; starting fresh");
    run_state_next_slot = 0;
    run_state_next_seq = 1;
    return false;
  }

  current_pick_index = best.pick_index;
  picks_woven = best.picks_woven;
  run_state_next_slot = (best_slot + 1) % RUN_STATE_SLOT_COUNT;
  run_state_next_seq = best.seq + 1;
  platform_log("[EEPROM] resumed at pick %d, %ld woven (slot %lu, seq %lu)\n",
               current_pick_index + 1, picks_woven,
               (unsigned long)best_slot, (unsigned long)best.seq);
  return true;
}
#endif
