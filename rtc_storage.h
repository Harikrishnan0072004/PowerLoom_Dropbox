#ifndef RTC_STORAGE_H
#define RTC_STORAGE_H

#include <limits.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* ==================== DS1307 RTC SRAM RUN-STATE ===================== */
/* Record layout (12 bytes, no padding), written whole in one I2C transaction:
 *   [0-3]   pick_index    uint32 little-endian
 *   [4-7]   picks_woven   uint32 little-endian
 *   [8]     physical_box (low nibble, 1..4) | machine_state (high nibble)
 *   [9]     reserved (bit 0) | seq (bits 1-4) | layout version (bits 5-7)
 *   [10-11] CRC-16/CCITT over bytes 0-9
 * There is no magic word: the version field, the CRC and the range checks
 * below each reject a different class of stale or damaged record.
 * The DS1307 address pointer wraps into the clock registers past 0x3F, so
 * every access below stays inside 0x08-0x37. 
 *   [9]     coil_charge (bit 0) | seq (bits 1-4) | layout version (bits 5-7)*/
#define RTC_RECORD_LEN     12
#define RTC_SLOT_COUNT     2
#define RTC_SRAM_FIRST     0x08
#define RTC_SELFTEST_ADDR  0x30
#define RTC_SELFTEST_LEN   8
#define RTC_LAYOUT_VERSION 3

static uint8_t rtc_next_seq  = 1;
static uint8_t rtc_next_slot = 0;

struct RtcRunRecord {
  uint32_t pick_index;
  uint32_t picks_woven;
  uint8_t  seq;
  uint8_t  physical_box;
  uint8_t  state;
  bool     coil_charge;
};

static uint16_t rtc_crc16_ccitt(const uint8_t *data, size_t length) {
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

static uint8_t rtc_clamp_box(int box) {
  return (box >= 1 && box <= 4) ? (uint8_t)box : 0;
}

static void rtc_pack_record(uint8_t out[RTC_RECORD_LEN], const RtcRunRecord *r) {
  const uint32_t index = r->pick_index;
  out[0] = (uint8_t)(index & 0xFF);
  out[1] = (uint8_t)((index >> 8) & 0xFF);
  out[2] = (uint8_t)((index >> 16) & 0xFF);
  out[3] = (uint8_t)((index >> 24) & 0xFF);
  out[4] = (uint8_t)(r->picks_woven & 0xFF);
  out[5] = (uint8_t)((r->picks_woven >> 8) & 0xFF);
  out[6] = (uint8_t)((r->picks_woven >> 16) & 0xFF);
  out[7] = (uint8_t)((r->picks_woven >> 24) & 0xFF);
  out[8] = (uint8_t)(rtc_clamp_box(r->physical_box) | ((r->state & 0x0F) << 4));
  out[9] = (uint8_t)((r->coil_charge ? 1u : 0u) |
                     ((r->seq & 0x0F) << 1) |
                     ((RTC_LAYOUT_VERSION & 0x07) << 5));

  const uint16_t crc = rtc_crc16_ccitt(out, 10);
  out[10] = (uint8_t)(crc & 0xFF);
  out[11] = (uint8_t)(crc >> 8);
}

static bool rtc_unpack_record(const uint8_t in[RTC_RECORD_LEN], RtcRunRecord *r) {
  if (((in[9] >> 5) & 0x07) != RTC_LAYOUT_VERSION)
    return false;

  const uint16_t stored_crc = (uint16_t)(in[10] | ((uint16_t)in[11] << 8));
  if (stored_crc != rtc_crc16_ccitt(in, 10))
    return false;

  const uint32_t index = (uint32_t)in[0] | ((uint32_t)in[1] << 8) |
                         ((uint32_t)in[2] << 16) | ((uint32_t)in[3] << 24);
  if (index > (uint32_t)INT_MAX)
    return false;

  const uint8_t box = (uint8_t)(in[8] & 0x0F);
  if (box > 4)
    return false;

  r->pick_index   = index;
  r->picks_woven  = (uint32_t)in[4] | ((uint32_t)in[5] << 8) |
                    ((uint32_t)in[6] << 16) | ((uint32_t)in[7] << 24);
  r->physical_box = box;
  r->state        = (uint8_t)(in[8] >> 4);
  r->seq          = (uint8_t)((in[9] >> 1) & 0x0F);
  r->coil_charge  = (in[9] & 0x01) != 0;
  return true;
}

static bool rtc_sram_write(uint8_t address, const uint8_t *data, size_t length) {
  I2C_BUS.beginTransmission(RTC_I2C_ADDR);
  I2C_BUS.write(address);
  I2C_BUS.write(data, length);
  return I2C_BUS.endTransmission(true) == 0;
}

static bool rtc_sram_read(uint8_t address, uint8_t *data, size_t length) {
  I2C_BUS.beginTransmission(RTC_I2C_ADDR);
  I2C_BUS.write(address);
  if (I2C_BUS.endTransmission(false) != 0)
    return false;
  if (I2C_BUS.requestFrom((uint8_t)RTC_I2C_ADDR, (uint8_t)length) != (int)length)
    return false;
  for (size_t i = 0; i < length; i++)
    data[i] = (uint8_t)I2C_BUS.read();
  return true;
}

static uint8_t rtc_slot_address(uint8_t slot) {
  return (uint8_t)(RTC_SRAM_FIRST + slot * RTC_RECORD_LEN);
}

bool runstate_self_test() {
  static const uint8_t pattern[RTC_SELFTEST_LEN] = {
    0xA5, 0x5A, 0x3C, 0xC3, 0x00, 0xFF, 0x11, 0xEE
  };
  uint8_t readback[RTC_SELFTEST_LEN] = {0};

  if (!rtc_sram_write(RTC_SELFTEST_ADDR, pattern, sizeof(pattern))) {
    Serial.println("[RTC] SRAM self-test FAILED: no ACK -- check 0x68");
    return false;
  }
  if (!rtc_sram_read(RTC_SELFTEST_ADDR, readback, sizeof(readback))) {
    Serial.println("[RTC] SRAM self-test FAILED: read-back error");
    return false;
  }
  if (memcmp(pattern, readback, sizeof(pattern)) != 0) {
    Serial.println("[RTC] SRAM self-test FAILED: data mismatch");
    return false;
  }

  uint8_t seconds = 0;
  if (rtc_sram_read(0x00, &seconds, 1) && (seconds & 0x80))
    Serial.println("[RTC] clock halted (CH=1) -- time is not set");

  Serial.println("[RTC] SRAM self-test OK (0x68)");
  return true;
}

bool runstate_save() {
  RtcRunRecord rec;
  rec.pick_index   = (current_pick_index < 0) ? 0u : (uint32_t)current_pick_index;
  rec.picks_woven  = (picks_woven < 0) ? 0u : (uint32_t)picks_woven;
  rec.seq          = rtc_next_seq;
  rec.physical_box = rtc_clamp_box(physical_box);
  rec.state        = (uint8_t)machine_state;
  rec.coil_charge  = coil_charge;
  uint8_t buffer[RTC_RECORD_LEN];
  rtc_pack_record(buffer, &rec);

  if (!rtc_sram_write(rtc_slot_address(rtc_next_slot), buffer, sizeof(buffer))) {
    Serial.println("[RTC] run-state save FAILED (I2C error)");
    return false;
  }

  rtc_next_seq  = (uint8_t)((rtc_next_seq + 1) & 0x0F);
  rtc_next_slot = (uint8_t)((rtc_next_slot + 1) % RTC_SLOT_COUNT);
  return true;
}

bool runstate_load_latest() {
  RtcRunRecord best = {};
  bool have_best    = false;
  bool read_failed  = false;
  uint8_t best_slot = 0;

  for (uint8_t slot = 0; slot < RTC_SLOT_COUNT; slot++) {
    uint8_t buffer[RTC_RECORD_LEN];
    RtcRunRecord rec;

    if (!rtc_sram_read(rtc_slot_address(slot), buffer, sizeof(buffer))) {
      read_failed = true;
      continue;
    }
    if (!rtc_unpack_record(buffer, &rec))
      continue;

    if (!have_best) {
      best      = rec;
      have_best = true;
      best_slot = slot;
      continue;
    }

    const uint8_t distance = (uint8_t)((rec.seq - best.seq) & 0x0F);
    if (distance >= 1 && distance <= 8) {
      best      = rec;
      best_slot = slot;
    }
  }

  if (!have_best) {
    rtc_next_seq  = 1;
    rtc_next_slot = 0;
    if (read_failed) {
      Serial.println("[RTC] run-state read FAILED (I2C error)");
      return false;
    }
    Serial.println("[RTC] no valid run-state record; starting fresh");
    return false;
  }

  current_pick_index = (int)best.pick_index;
  picks_woven        = (long)best.picks_woven;
  physical_box       = (best.physical_box >= 1 && best.physical_box <= 4)
                       ? best.physical_box
                       : get_pick(current_pick_index).box;
  coil_charge        = best.coil_charge;
  rtc_next_seq       = (uint8_t)((best.seq + 1) & 0x0F);
  rtc_next_slot      = (uint8_t)((best_slot + 1) % RTC_SLOT_COUNT);

  if (read_failed)
     Serial.println("[RTC] one slot unreadable; using the valid copy");
  Serial.printf("[RTC] resumed at pick %d, %ld woven, coil_charge=%d (slot %u, seq %u)\n",
                current_pick_index + 1, picks_woven, coil_charge ? 1 : 0,
                (unsigned)best_slot, (unsigned)best.seq);
  return true;
}

#endif  // RTC_STORAGE_H
