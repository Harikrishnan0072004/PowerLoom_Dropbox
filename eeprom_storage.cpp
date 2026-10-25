#include "eeprom_storage.h"

#include <EEPROM.h>
#include <string.h>

namespace {
#if DROPBOX_FEATURE_RUNSTATE_EEPROM
const uint32_t RUN_STATE_MAGIC = 0x54524E31UL;
const uint32_t RUN_STATE_SLOT_COUNT =
    (EEPROM_TOTAL_BYTES / EEPROM_PAGE_BYTES) - 1;
const uint16_t RUN_STATE_TEST_ADDR =
    RUN_STATE_SLOT_COUNT * EEPROM_PAGE_BYTES;

uint32_t run_state_next_slot = 0;
uint32_t run_state_next_seq = 1;
#endif

#if DROPBOX_FEATURE_DESIGN_STORAGE
/** Calculate the checksum for a serialized design. */
uint32_t design_storage_checksum(const DesignStorage &stored) {
  const uint8_t *bytes = reinterpret_cast<const uint8_t *>(&stored);
  uint32_t hash = 2166136261UL;
  for (size_t i = 0; i < offsetof(DesignStorage, checksum); i++) {
    hash ^= bytes[i];
    hash *= 16777619UL;
  }
  return hash;
}
#endif

#if DROPBOX_FEATURE_RUNSTATE_EEPROM
/** Write one page-bounded payload to the external EEPROM. */
bool eeprom_write_page(uint16_t address, const uint8_t *data, uint8_t length) {
  I2C_BUS.beginTransmission(EEPROM_I2C_ADDR);
  I2C_BUS.write(static_cast<uint8_t>(address >> 8));
  I2C_BUS.write(static_cast<uint8_t>(address & 0xFF));
  I2C_BUS.write(data, length);
  if (I2C_BUS.endTransmission() != 0) return false;
  delay(5);
  return true;
}

/** Read a byte range from the external EEPROM. */
bool eeprom_read_bytes(uint16_t address, uint8_t *data, uint8_t length) {
  I2C_BUS.beginTransmission(EEPROM_I2C_ADDR);
  I2C_BUS.write(static_cast<uint8_t>(address >> 8));
  I2C_BUS.write(static_cast<uint8_t>(address & 0xFF));
  if (I2C_BUS.endTransmission(false) != 0) return false;
  if (I2C_BUS.requestFrom(EEPROM_I2C_ADDR, static_cast<int>(length)) != length)
    return false;
  for (uint8_t i = 0; i < length; i++) data[i] = I2C_BUS.read();
  return true;
}

/** Calculate the checksum for a run-state log record. */
uint32_t runstate_checksum(const RunStateRecord &record) {
  const uint8_t *bytes = reinterpret_cast<const uint8_t *>(&record);
  uint32_t hash = 2166136261UL;
  for (size_t i = 0; i < offsetof(RunStateRecord, checksum); i++) {
    hash ^= bytes[i];
    hash *= 16777619UL;
  }
  return hash;
}
#endif
}

#if DROPBOX_FEATURE_DESIGN_STORAGE
const size_t DESIGN_STORAGE_BYTES = sizeof(DesignStorage);

/** Persist the active design through the board's EEPROM emulation. */
bool design_save_flash() {
  DesignStorage stored = {};
  stored.magic = DESIGN_STORAGE_MAGIC;
  stored.version = DESIGN_STORAGE_VERSION;
  stored.count = spec_count;
  for (int i = 0; i < spec_count; i++) {
    stored.blocks[i] = design_spec[i];
  }
  stored.checksum = design_storage_checksum(stored);

  EEPROM.put(0, stored);
  if (!EEPROM.commit()) {
    Serial.println("[FLASH] Save failed");
    return false;
  }
  Serial.printf("[FLASH] Design saved (%d blocks, %d picks)\n",
                spec_count, design_total_picks());
  return true;
}

/** Load and validate the saved design before making it active. */
bool design_load_flash() {
  DesignStorage stored = {};
  EEPROM.get(0, stored);

  if (stored.magic != DESIGN_STORAGE_MAGIC ||
      stored.version != DESIGN_STORAGE_VERSION ||
      stored.count == 0 || stored.count > MAX_BLOCKS ||
      stored.checksum != design_storage_checksum(stored)) {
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

  Serial.printf("[FLASH] Design loaded (%d blocks, %d picks)\n",
                spec_count, design_total_picks());
  return true;
}
#endif

#if DROPBOX_FEATURE_RUNSTATE_EEPROM
bool run_state_dirty = false;

/** Mark the current run position for persistence on the next loop pass. */
void mark_run_state_dirty() {
  run_state_dirty = true;
}

/** Verify that the external run-state EEPROM is writable and readable. */
bool eeprom_self_test() {
  const uint8_t pattern[8] = {
    0xA5, 0x5A, 0x3C, 0xC3, 0x00, 0xFF, 0x11, 0xEE
  };
  uint8_t readback[8] = {0};

  if (!eeprom_write_page(RUN_STATE_TEST_ADDR, pattern, sizeof(pattern))) {
    Serial.println("[EEPROM] self-test FAILED: no ACK -- check wiring/address");
    return false;
  }
  if (!eeprom_read_bytes(RUN_STATE_TEST_ADDR, readback, sizeof(readback))) {
    Serial.println("[EEPROM] self-test FAILED: read-back error");
    return false;
  }
  if (memcmp(pattern, readback, sizeof(pattern)) != 0) {
    Serial.println("[EEPROM] self-test FAILED: data mismatch -- is WP tied high?");
    return false;
  }
  Serial.println("[EEPROM] self-test OK (24C32 present, writable)");
  return true;
}
#endif

#if DROPBOX_FEATURE_RUNSTATE_EEPROM
/** Append the current run position to the external EEPROM log. */
bool runstate_save() {
  RunStateRecord record;
  record.magic = RUN_STATE_MAGIC;
  record.seq = run_state_next_seq;
  record.pick_index = current_pick_index;
  record.picks_woven = picks_woven;
  record.state = static_cast<uint8_t>(machine_state);
  record._pad[0] = record._pad[1] = record._pad[2] = 0;
  record.checksum = runstate_checksum(record);

  const uint16_t address =
      static_cast<uint16_t>(run_state_next_slot * EEPROM_PAGE_BYTES);
  if (!eeprom_write_page(
          address, reinterpret_cast<const uint8_t *>(&record), sizeof(record))) {
    Serial.println("[EEPROM] run-state save FAILED (I2C error)");
    return false;
  }
  run_state_next_seq++;
  run_state_next_slot = (run_state_next_slot + 1) % RUN_STATE_SLOT_COUNT;
  return true;
}
#endif

#if DROPBOX_FEATURE_RUNSTATE_EEPROM
/** Restore the newest valid run-position record from the external EEPROM. */
bool runstate_load_latest() {
  RunStateRecord best = {};
  bool have_best = false;
  uint32_t best_slot = 0;

  for (uint32_t slot = 0; slot < RUN_STATE_SLOT_COUNT; slot++) {
    RunStateRecord record;
    if (!eeprom_read_bytes(static_cast<uint16_t>(slot * EEPROM_PAGE_BYTES),
                           reinterpret_cast<uint8_t *>(&record), sizeof(record))) {
      continue;
    }
    if (record.magic != RUN_STATE_MAGIC) continue;
    if (record.checksum != runstate_checksum(record)) continue;
    if (!have_best || record.seq > best.seq) {
      best = record;
      have_best = true;
      best_slot = slot;
    }
  }

  if (!have_best) {
    Serial.println("[EEPROM] no valid run-state record found; starting fresh");
    run_state_next_slot = 0;
    run_state_next_seq = 1;
    return false;
  }

  current_pick_index = best.pick_index;
  picks_woven = best.picks_woven;
  run_state_next_slot = (best_slot + 1) % RUN_STATE_SLOT_COUNT;
  run_state_next_seq = best.seq + 1;
  Serial.printf("[EEPROM] resumed at pick %d, %ld woven (slot %lu, seq %lu)\n",
                current_pick_index + 1, picks_woven,
                static_cast<unsigned long>(best_slot),
                static_cast<unsigned long>(best.seq));
  return true;
}
#endif
