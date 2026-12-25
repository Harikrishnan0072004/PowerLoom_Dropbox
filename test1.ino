#include <Wire.h>
#include <EEPROM.h>
#include <stddef.h>
#include <string.h>
//#define version 1 

#define USE_LCD_16X2     1   // 1 = 16x2 LCD (lcd_16x2.h), 0 = 20x4 LCD
#define USE_RTC_STORAGE  1   // 1 = DS1307 RTC SRAM (rtc_storage.h), 0 = 24C32 EEPROM
#define ENCODER_SWITCH 18   
#define BREAK_SENSOR   19  

#define LED_A          14   
#define LED_B          15  

const uint8_t BCD_PINS[4] = { 22, 26, 27, 28 };   // A, B, C, D  (A = LSB)

#define BCD_BLANK 15

#define I2C_BUS  Wire1          // GP6/GP7 are i2c1, NOT i2c0
#define I2C_SDA  6
#define I2C_SCL  7
#define LCD_ADDR 0x27            // some backpacks are 0x3F. SCAN IT.

#if USE_RTC_STORAGE
 #define I2C_HZ       100000UL  // DS1307 max I2C clock is 100 kHz
 #define RTC_I2C_ADDR 0x68
#else
 #define I2C_HZ             400000UL
 #define EEPROM_I2C_ADDR    0x50
 #define EEPROM_PAGE_BYTES  32     // 24C32 page size -- writes must not cross this
 #define EEPROM_TOTAL_BYTES 4096   // 24C32 = 32Kbit
#endif

#define LCD_BIT_RS 0x01
#define LCD_BIT_RW 0x02
#define LCD_BIT_EN 0x04
#define LCD_BIT_BL 0x08          // backlight

#if USE_LCD_16X2 
 #define LCD_COLS 16
 #define LCD_ROWS 2
#else
 #define LCD_COLS 20
 #define LCD_ROWS 4
#endif
/* --- 4x4 MATRIX KEYPAD --- */
#define KP_ROWS 4
#define KP_COLS 4
#define KEY_DEBOUNCE_MS     25
#define KEY_REPEAT_DELAY_MS 500
#define KEY_REPEAT_RATE_MS  120

const uint8_t KP_ROW_PINS[KP_ROWS] = {  13,  11, 9, 8 };
const uint8_t KP_COL_PINS[KP_COLS] = { 20, 21, 12, 10 };

const char KEYMAP[KP_ROWS][KP_COLS] = {
   {'1', '2', '3', '4'},  
  {'5', '6', '7', '8'},  
  {'9', '0', '*', 'L'}, 
  {'B', 'R', '#', 'A'}   
};
#define LOOM_STOP_TIMEOUT_MS 2000
#define TIMEOUT 60000


/* ============================ DESIGN DATA =========================== */
#define MAX_BLOCKS          500
//#define MAX_PICKS_TOTAL    40000   // 40,000 x 4 = ~156 KB (safe on 264 KB Pico)
#define MAX_PICKS_PER_BLOCK 9999

struct PatternBlock {   //bitfield for 2 bit box and 14 bit for picks 
  uint16_t box   : 2;
  uint16_t picks : 14;
};
PatternBlock design_blocks[MAX_BLOCKS];

#define DESIGN_STORAGE_MAGIC   0x544C5431UL
#define DESIGN_STORAGE_VERSION 2

struct DesignStorage {
  uint32_t magic;
  uint16_t version;
  uint16_t count;
  PatternBlock blocks[MAX_BLOCKS];
  uint32_t checksum;
};

const size_t DESIGN_STORAGE_BYTES = sizeof(DesignStorage);

struct RunStateRecord {
  uint32_t magic;
  uint32_t seq;
  int32_t  pick_index;
  long     picks_woven;
  uint8_t  state;
  uint8_t  physical_box;
  uint8_t  coil_charge;
  uint8_t  _pad;
  uint32_t checksum;
};

const PatternBlock DEFAULT_SPEC[] = {
  {0, 2}, {1, 2}, {2, 2}, {3, 2}, {2, 2}, {1, 2} };
const int DEFAULT_SPEC_COUNT = sizeof(DEFAULT_SPEC) / sizeof(DEFAULT_SPEC[0]); //number of element


int block_count = 0;
struct PickEntry {
  uint32_t box     : 3;   // 1..4
  uint32_t set_pos : 14;  // 1..9999
  uint32_t set_len : 14;  // 1..9999
  uint32_t _reserved : 1;
};
// PickEntry SHUTTLE_PICKS[MAX_PICKS_TOTAL];
int total_picks = 0;
bool     coil_discharge_pending = false;
uint32_t coil_discharge_ms      = 0;
#define  COIL_DISCHARGE_CONFIRM_MS 2000
bool coil_charge           = false;
int  current_pick_index    = 0;
long picks_woven           = 0;
int  physical_box          = 1;
volatile bool last_switch_state     = true;
volatile bool break_fell = false;
volatile int encoder_irq_state = 0;
volatile bool loom_running = false;
volatile uint32_t last_encoder_edge_ms = 0;
void hightolow() {
  encoder_irq_state = 1;
}

void lowtohigh() {
  encoder_irq_state = 0;
}

void encoder_isr() {
  last_encoder_edge_ms = millis();
  loom_running = true;
  if (digitalRead(ENCODER_SWITCH) == LOW) {
    hightolow();
  } else {
    lowtohigh();
  }
}
void break_isr() {
  break_fell = true;
}

enum MachineState { ST_RUN };
MachineState machine_state = ST_RUN;

#define HB_LED LED_BUILTIN        // GP25 on a Pico

uint32_t hb_last = 0;
uint8_t  hb_step = 0;

void hb_pattern(uint16_t on_ms, uint16_t off_ms) {
  uint32_t now = millis();
  bool lit = digitalRead(HB_LED);
  uint32_t want = lit ? on_ms : off_ms;
  if ((uint32_t)(now - hb_last) >= want) {
    hb_last = now;
    digitalWrite(HB_LED, !lit);
  }
}

/* Blocking blink, used only in setup() before the main loop exists. */
void hb_blink(int times, int ms) {
  for (int i = 0; i < times; i++) {
    digitalWrite(HB_LED, HIGH); delay(ms);
    digitalWrite(HB_LED, LOW);  delay(ms);
  }
}

void i2c_scan() {
  Serial.println("[I2C] scanning...");
  int found = 0;
  for (uint8_t a = 1; a < 127; a++) {
    I2C_BUS.beginTransmission(a);
    if (I2C_BUS.endTransmission() == 0) {
      Serial.printf("[I2C]   device at 0x%02X\n", a);
      found++;
    }
  }
  if (found == 0)
    Serial.println("[I2C]   NOTHING FOUND -- check SDA/SCL wiring and power");
  else
    Serial.printf("[I2C]   %d device(s). LCD_ADDR is set to 0x%02X\n",
                  found, LCD_ADDR);
}

/* ==================== BCD DECODER DRIVE ============================= */
void bcd_init() {
  for (int i = 0; i < 4; i++) pinMode(BCD_PINS[i], OUTPUT);
  for (int i = 0; i < 4; i++)
    digitalWrite(BCD_PINS[i], (BCD_BLANK >> i) & 1);   // power up blank
}

/* 1..4 shows a box. Anything else (e.g. -1) blanks the display. */
void display_box_number(int box) {
  int code = (box >= 0 && box <= 9) ? box : BCD_BLANK;
  for (int i = 0; i < 4; i++)
    digitalWrite(BCD_PINS[i], (code >> i) & 1);        // bit i -> A,B,C,D
}


uint8_t lcd_backlight = LCD_BIT_BL;

void lcd_i2c_write(uint8_t data) {
  I2C_BUS.beginTransmission(LCD_ADDR);
  I2C_BUS.write(data);
  I2C_BUS.endTransmission();
}

void lcd_pulse_enable(uint8_t data) {
  lcd_i2c_write(data | LCD_BIT_EN);
  delayMicroseconds(1);
  lcd_i2c_write(data & ~LCD_BIT_EN);
  delayMicroseconds(50);
}

void lcd_write4(uint8_t nibble, uint8_t mode) {
  lcd_pulse_enable(((nibble & 0x0F) << 4) | mode | lcd_backlight);
}

void lcd_send(uint8_t value, bool is_data) {
  uint8_t mode = is_data ? LCD_BIT_RS : 0x00;
  lcd_write4(value >> 4,   mode);
  lcd_write4(value & 0x0F, mode);
}

bool lcd_is_allowed_char(char c) {
  if (c == '\0') return false;
  if (c >= 'A' && c <= 'Z') return true;
  if (c >= 'a' && c <= 'z') return true;
  if (c >= '0' && c <= '9') return true;
  if (c == '\x01') return true;
  return strchr(" []{}-/:*#+=><_?.()", c) != nullptr;
}

void lcd_command(uint8_t cmd) { lcd_send(cmd, false); }

void lcd_char(char c) {
  if (!lcd_is_allowed_char(c)) {
    Serial.printf("[LCD] blocked unknown char: 0x%02X\n", (uint8_t)c);
    c = ' ';  // show empty space and keep 20-col alignment
  }
  lcd_send((uint8_t)c, true);
}

char lcd_cache[LCD_ROWS][LCD_COLS];

void lcd_clear() {
  lcd_command(0x01);
  memset(lcd_cache, ' ', sizeof(lcd_cache));
  delay(2);
}

void lcd_set_cursor(uint8_t col, uint8_t row) {
  #if USE_LCD_16X2
  static const uint8_t row_offsets[] = { 0x00, 0x40 };
  #else
  static const uint8_t row_offsets[] = { 0x00, 0x40, 0x14, 0x54 };
  #endif
  if (row >= LCD_ROWS) row = LCD_ROWS - 1;
  lcd_command(0x80 | (col + row_offsets[row]));
}

void lcd_backlight_set(bool on) {
  lcd_backlight = on ? LCD_BIT_BL : 0x00;
  lcd_i2c_write(lcd_backlight);
}

bool lcd_init() {

  /* setSDA/setSCL return false if the pin cannot be routed to THIS bus.
   * Must be called BEFORE begin() -- after begin() they are ignored. */
  bool ok_sda = I2C_BUS.setSDA(I2C_SDA);
  bool ok_scl = I2C_BUS.setSCL(I2C_SCL);
  if (!ok_sda || !ok_scl)
    Serial.printf("[I2C] BAD PIN: SDA %s, SCL %s -- wrong bus object?\n",
                  ok_sda ? "ok" : "REJECTED", ok_scl ? "ok" : "REJECTED");

  I2C_BUS.begin();
  I2C_BUS.setClock(I2C_HZ);
  // Test if LCD is responding before sending LCD setup commands
  I2C_BUS.beginTransmission(LCD_ADDR);
  uint8_t err = I2C_BUS.endTransmission();
  if (err != 0) {
    Serial.printf("[LCD] self-test FAILED(err=%u): no ACK at 0x%02X  \n",err, LCD_ADDR);
    return false;
  }
  Serial.printf("[LCD] self-test OK (0x%02X present)\n", LCD_ADDR);

  delay(50);                  // HD44780 needs >40ms after power-up

  /* Wake-up: three 0x03 nibbles force 8-bit mode from any unknown state,
   * then 0x02 switches to 4-bit. Timings are datasheet minimums. */
  lcd_write4(0x03, 0); delay(5);
  lcd_write4(0x03, 0); delayMicroseconds(150);
  lcd_write4(0x03, 0); delayMicroseconds(150);
  lcd_write4(0x02, 0);

  lcd_command(0x28);   // 4-bit, 2-line, 5x8 font
  lcd_command(0x0C);   // display on, cursor off, blink off
  lcd_command(0x06);   // entry mode: increment, no shift
  static const uint8_t lcd_glyph_tick[8] = {
    0x00, 0x01, 0x03, 0x16, 0x1C, 0x08, 0x00, 0x00
  };
  lcd_command(0x40 | (1 << 3));
  for (uint8_t i = 0; i < 8; i++) lcd_send(lcd_glyph_tick[i], true);
  lcd_clear();

#if defined(USE_LCD_16X2) && USE_LCD_16X2
  static const uint8_t row_offsets[2] = {0x00, 0x40};
  const uint8_t rows = 2, cols = 16;
#else
  static const uint8_t row_offsets[4] = {0x00, 0x40, 0x14, 0x54};
  const uint8_t rows = 4, cols = 20;
#endif

  for (uint8_t row = 0; row < rows; row++) {
    lcd_command(0x80 | row_offsets[row]); // Move cursor to start of row
    for (uint8_t col = 0; col < cols; col++) {
      lcd_send(0xFF, true);               // 0xFF = solid 5x8 block character
    }
  }

  delay(1500);  // Keep all blocks lit for 500ms
  lcd_clear(); // Clear screen before normal program text starts
  return true;
}


void lcd_print_line(uint8_t row, const char *str) {
  if (row >= LCD_ROWS) return;

  char next[LCD_COLS];
  uint8_t i = 0;
  while (str[i] != '\0' && i < LCD_COLS) {
    next[i] = lcd_is_allowed_char(str[i]) ? str[i] : ' ';
    i++;
  }
  while (i < LCD_COLS) {
    next[i] = ' ';
    i++;
  }

  int last_col = -2;
  for (uint8_t col = 0; col < LCD_COLS; col++) {
    if (next[col] != lcd_cache[row][col]) {
      if ((int)col != last_col + 1) lcd_set_cursor(col, row);
      lcd_char(next[col]);
      lcd_cache[row][col] = next[col];
      last_col = col;
    }
  }
}

const char* box_label(int box) {
  switch (box) {
    case 1: return "Base Level";
    case 2: return "Lift +1";
    case 3: return "Lift +2";
    case 4: return "Full Lift";
    default: return "";
  }
}

void keypad_init() {
  for (int r = 0; r < KP_ROWS; r++) {
    pinMode(KP_ROW_PINS[r], OUTPUT);
    digitalWrite(KP_ROW_PINS[r], LOW);    // latch a 0 in the output reg
    pinMode(KP_ROW_PINS[r], INPUT);       // then float it
  }
  for (int c = 0; c < KP_COLS; c++)
    pinMode(KP_COL_PINS[c], INPUT_PULLUP);  // idle HIGH
}

char keypad_scan_raw() {
  for (int r = 0; r < KP_ROWS; r++) {
    pinMode(KP_ROW_PINS[r], OUTPUT);      // direction IS the enable
    delayMicroseconds(5);
    for (int c = 0; c < KP_COLS; c++) {
      if (digitalRead(KP_COL_PINS[c]) == LOW) {
        pinMode(KP_ROW_PINS[r], INPUT);
        return KEYMAP[r][c];
      }
    }
    pinMode(KP_ROW_PINS[r], INPUT);
  }
  return 0;
}

char keypad_read(bool allow_repeat) {
  static char     stable      = 0;
  static char     candidate   = 0;
  static uint32_t settle_at   = 0;
  static uint32_t next_repeat = 0;

  char now = keypad_scan_raw();
  uint32_t t = millis();

  if (now != candidate) {                       // changed: restart debounce
    candidate = now;
    settle_at = t + KEY_DEBOUNCE_MS;
    return 0;
  }

  if ((int32_t)(t - settle_at) < 0) return 0;   // still bouncing

  if (candidate != stable) {                    // debounced transition
    stable = candidate;
    if (stable != 0) {
      next_repeat = t + KEY_REPEAT_DELAY_MS;
      Serial.printf("[KEY] '%c' pressed  (state=%d)\n", stable, machine_state);
      return stable;                            // fire on PRESS
    }
    return 0;                                   // release: nothing
  }

  /* Key is being HELD. */
  if (allow_repeat && stable != 0 && (int32_t)(t - next_repeat) >= 0) {
    next_repeat = t + KEY_REPEAT_RATE_MS;
    Serial.printf("[KEY] '%c' repeat   (state=%d)\n", stable, machine_state);
    return stable;
  }
  return 0;
}

char keypad_get_key()        { return keypad_read(false); }  // menus, data entry
char keypad_get_key_repeat() { return keypad_read(true);  }  // jogging

/* ========================= DESIGN HANDLING ========================== */
void design_load_default() {
  block_count = 0;
  for (int i = 0; i < DEFAULT_SPEC_COUNT && i < MAX_BLOCKS; i++)
    design_blocks[block_count++] = DEFAULT_SPEC[i];
}

int design_total_picks() {
  int sum = 0;
  for (int i = 0; i < block_count; i++) 
  sum += design_blocks[i].picks;
  return sum;
}

uint32_t design_storage_checksum(const DesignStorage &stored) {
  const uint8_t *bytes = reinterpret_cast<const uint8_t *>(&stored);
  uint32_t hash = 2166136261UL;  // FNV-1a
  for (size_t i = 0; i < offsetof(DesignStorage, checksum); i++) {
    hash ^= bytes[i];
    hash *= 16777619UL;
  }
  return hash;
}

bool design_save_flash() {
  DesignStorage stored = {};
  stored.magic = DESIGN_STORAGE_MAGIC;
  stored.version = DESIGN_STORAGE_VERSION;
  stored.count = block_count;
  for (int i = 0; i < block_count; i++)
    stored.blocks[i] = design_blocks[i];
  stored.checksum = design_storage_checksum(stored);

  EEPROM.put(0, stored);
  if (!EEPROM.commit()) {  // Erase-And-rewrite that  
    Serial.println("[FLASH] Save failed");
    return false;
  }
  Serial.printf("[FLASH] Design saved (%d blocks, %d picks)\n",
                block_count, design_total_picks());
  return true;
}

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
 if (stored.blocks[i].picks == 0 ||
    stored.blocks[i].picks > MAX_PICKS_PER_BLOCK) {
      return false;
    }
    total += stored.blocks[i].picks;
//    if (total > MAX_PICKS_TOTAL) return false;
  }

  block_count = stored.count;
  for (int i = 0; i < block_count; i++)
    design_blocks[i] = stored.blocks[i];

  Serial.printf("[FLASH] Design loaded (%d blocks, %d picks)\n",
                block_count, design_total_picks());
  return true;
}

PickEntry get_pick(int pattern_index) {
  PickEntry entry = {1, 1, 1, 0};
  int start = 0;
  for (int i = 0; i < block_count; i++) {
    int len = design_blocks[i].picks;
    if (pattern_index < start + len) {     // Is pattern_index inside block i?
      entry.box     = design_blocks[i].box + 1;
      entry.set_pos = (pattern_index - start) + 1;
      entry.set_len = len;
      return entry;
    }
    start += len;                          // Jump to the start of the next block
  }
  return entry;
}

int wrap_pick(int i) {
  if (total_picks <= 0) return 0;
  int r = i % total_picks;
  if (r < 0) r += total_picks;
  return r;
}

void design_print_serial() {
  Serial.printf("\n--- DESIGN (%d blocks, %d picks) ---\n",
                block_count, design_total_picks());
  for (int i = 0; i < block_count; i++)
    Serial.printf("  Blk %2d : BOX %d x %3d picks  (%s)\n",
                  i + 1, design_blocks[i].box + 1, design_blocks[i].picks,
                  box_label(design_blocks[i].box + 1 ));
  Serial.println("-----------------------------------");
}


#if !USE_LCD_16X2
void ui_error(const char *msg) {
  lcd_print_line(3, msg);
  Serial.printf("[INPUT REJECTED] %s\n", msg);
  delay(900);
}
#endif

bool     run_state_dirty     = false;

void mark_run_state_dirty() { run_state_dirty = true; }

#if USE_RTC_STORAGE
#include "rtc_storage.h"
#else
#define RUN_STATE_MAGIC       0x54524E31UL   // 'TRN1'
#define RUN_STATE_SLOT_COUNT  ((EEPROM_TOTAL_BYTES / EEPROM_PAGE_BYTES) - 1)  // 127; last page = self-test scratch
#define RUN_STATE_TEST_ADDR   (RUN_STATE_SLOT_COUNT * EEPROM_PAGE_BYTES)      // 4064

uint32_t run_state_next_slot = 0;
uint32_t run_state_next_seq  = 1;

bool eeprom_write_page(uint16_t addr, const uint8_t *data, uint8_t len) {
  I2C_BUS.beginTransmission(EEPROM_I2C_ADDR);
  I2C_BUS.write((uint8_t)(addr >> 8));
  I2C_BUS.write((uint8_t)(addr & 0xFF));
  I2C_BUS.write(data, len);
  if (I2C_BUS.endTransmission() != 0) return false;
  delay(5);                 // tWR internal write cycle, datasheet max ~5ms
  return true;
}

bool eeprom_read_bytes(uint16_t addr, uint8_t *data, uint8_t len) {
  I2C_BUS.beginTransmission(EEPROM_I2C_ADDR);
  I2C_BUS.write((uint8_t)(addr >> 8));
  I2C_BUS.write((uint8_t)(addr & 0xFF));
  if (I2C_BUS.endTransmission(false) != 0) return false;   // repeated start, no stop
  if (I2C_BUS.requestFrom(EEPROM_I2C_ADDR, (int)len) != len) return false;
  for (uint8_t i = 0; i < len; i++) data[i] = I2C_BUS.read();
  return true;
}

bool eeprom_self_test() {
  uint8_t pattern[8] = { 0xA5, 0x5A, 0x3C, 0xC3, 0x00, 0xFF, 0x11, 0xEE };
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

uint32_t runstate_checksum(const RunStateRecord &rec) {
  const uint8_t *bytes = reinterpret_cast<const uint8_t *>(&rec);
  uint32_t hash = 2166136261UL;   // FNV-1a, same scheme as design_storage_checksum
  for (size_t i = 0; i < offsetof(RunStateRecord, checksum); i++) {
    hash ^= bytes[i];
    hash *= 16777619UL;
  }
  return hash;
}

bool runstate_save() {
  RunStateRecord rec;
  rec.magic       = RUN_STATE_MAGIC;
  rec.seq         = run_state_next_seq;
  rec.pick_index  = current_pick_index;
  rec.picks_woven = picks_woven;
  rec.state       = (uint8_t)machine_state;
  rec.physical_box = (uint8_t)physical_box;
  rec.coil_charge  = coil_charge ? 1 : 0;
  rec._pad = 0;
  rec.checksum    = runstate_checksum(rec);

  uint16_t addr = (uint16_t)(run_state_next_slot * EEPROM_PAGE_BYTES);
  bool ok = eeprom_write_page(addr, reinterpret_cast<const uint8_t *>(&rec), sizeof(rec));
  if (!ok) {
    Serial.println("[EEPROM] run-state save FAILED (I2C error)");
    return false;
  }
  run_state_next_seq++;
  run_state_next_slot = (run_state_next_slot + 1) % RUN_STATE_SLOT_COUNT;
  return true;
}


bool runstate_load_latest() {
  RunStateRecord best = {};
  bool have_best = false;
  uint32_t best_slot = 0;

  for (uint32_t s = 0; s < RUN_STATE_SLOT_COUNT; s++) {
    RunStateRecord rec;
    if (!eeprom_read_bytes((uint16_t)(s * EEPROM_PAGE_BYTES),
                            reinterpret_cast<uint8_t *>(&rec), sizeof(rec)))
      continue;
    if (rec.magic != RUN_STATE_MAGIC) continue;
    if (rec.checksum != runstate_checksum(rec)) continue;
    if (!have_best || rec.seq > best.seq) { best = rec; have_best = true; best_slot = s; }
  }

  if (!have_best) {
    Serial.println("[EEPROM] no valid run-state record found; starting fresh");
    run_state_next_slot = 0;
    run_state_next_seq  = 1;
    return false;
  }

  current_pick_index = best.pick_index;
  picks_woven         = best.picks_woven;
  physical_box        = (best.physical_box >= 1 && best.physical_box <= 4)? best.physical_box : get_pick(current_pick_index).box;
  coil_charge         = (best.coil_charge != 0);
  run_state_next_slot = (best_slot + 1) % RUN_STATE_SLOT_COUNT;
  run_state_next_seq  = best.seq + 1;
  Serial.printf("[EEPROM] resumed at pick %d, %ld woven (slot %lu, seq %lu)\n",
                current_pick_index + 1, picks_woven,
                (unsigned long)best_slot, (unsigned long)best.seq);
  return true;
}
#endif  // USE_RTC_STORAGE


void update_outputs(int pattern_index);

#if USE_LCD_16X2
#include "lcd_16x2.h"
#else
enum EntryStage { ASK_BOX, ASK_PICKS };

void program_design() {
  EntryStage stage = ASK_BOX;
  int box = 0, picks = 0;
  bool dirty = true;
  char line[LCD_COLS + 1];

  int previous_count = block_count;
  PatternBlock previous_spec[MAX_BLOCKS];
  for (int i = 0; i < previous_count; i++) previous_spec[i] = design_blocks[i];

  digitalWrite(LED_A, LOW);
  digitalWrite(LED_B, LOW);
  display_box_number(-1);

  block_count = 0;
  Serial.println("\n[PROGRAM MODE] 1-4=box  0-9=picks  #=confirm  *=cancel");

  while (true) {
    if (dirty) {
      if (stage == ASK_BOX) {
        lcd_print_line(0, "-- PROGRAM DESIGN --");
        snprintf(line, sizeof(line), "Block %d of %d",
                 block_count + 1, MAX_BLOCKS);
        lcd_print_line(1, line);
        snprintf(line, sizeof(line), "Total picks: %d", design_total_picks());
        lcd_print_line(2, line);
        lcd_print_line(3, "BOX? 1-4 #RUN *BACK");
      } else {
        snprintf(line, sizeof(line), "BOX %d  %s", box, box_label(box));
        lcd_print_line(0, line);
        lcd_print_line(1, "How many picks?");
        snprintf(line, sizeof(line), "> %d_", picks);
        lcd_print_line(2, line);
        lcd_print_line(3, "#=OK  *=CLR");
      }
      dirty = false;
    }

    char k = keypad_get_key();
    if (k == 0) continue;

    if (stage == ASK_BOX) {
      if (k >= '1' && k <= '4') {
        box = k - '0'; picks = 0; stage = ASK_PICKS; dirty = true;
      } else if (k == '#') {
        if (block_count == 0) { ui_error("EMPTY - add a block"); dirty = true; }
        else break;
      } else if (k == '*') {
        block_count = previous_count;
        for (int i = 0; i < block_count; i++) design_blocks[i] = previous_spec[i];
        Serial.println("[PROGRAM MODE] cancelled -- previous design kept");
        lcd_print_line(0, "CANCELLED");
        lcd_print_line(1, "Previous design kept");
        lcd_print_line(2, "");
        lcd_print_line(3, "");
        delay(900);
        return;
      } else { ui_error("BOX must be 1-4"); dirty = true; }
    }
    else {
      if (k >= '0' && k <= '9') {
        int next = picks * 10 + (k - '0');
        if (next <= MAX_PICKS_PER_BLOCK) { picks = next; dirty = true; }
        else { ui_error("Max 9999 picks"); dirty = true; }
      }
      else if (k == '#') {
        if (picks == 0) {
          ui_error("Picks must be > 0");
        } else if (block_count >= MAX_BLOCKS) {
          ui_error("Block limit reached");
        // } else if (design_total_picks() + picks > MAX_PICKS_TOTAL) {
        //   snprintf(line, sizeof(line), "Over %d pick limit", MAX_PICKS_TOTAL);
        //   ui_error(line);
        } else {
          design_blocks[block_count].box   = box - 1;
          design_blocks[block_count].picks = picks;
          block_count++;
          Serial.printf("  stored Blk %2d : BOX %d x %d\n", block_count, box, picks);
          stage = ASK_BOX;
        }
        dirty = true;
      }
      else if (k == '*') {
        if (picks > 0) picks = 0; else stage = ASK_BOX;
        dirty = true;
      }
    }
  }

  design_print_serial();
  if (!design_save_flash())
    lcd_print_line(3, "FLASH SAVE FAILED");
  lcd_print_line(0, "DESIGN LOADED");
  snprintf(line, sizeof(line), "Blocks : %d", block_count);
  lcd_print_line(1, line);
  snprintf(line, sizeof(line), "Picks  : %d", design_total_picks());
  lcd_print_line(2, line);
  lcd_print_line(3, "");
  delay(1500);
}


void design_view() {
  char line[LCD_COLS + 1];
  int page = 0;
  int page_count = (block_count + 1) / 2;
  if (page_count < 1) page_count = 1;
  bool dirty = true;

  while (true) {
    if (dirty) {
      lcd_print_line(0, "-- CURRENT DESIGN --");

      int first = page * 2;
      if (first < block_count) {
        snprintf(line, sizeof(line), "B%02d Box%d x %3d", first + 1,
                 design_blocks[first].box + 1 , design_blocks[first].picks);
        lcd_print_line(1, line);
      } else {
        lcd_print_line(1, "");
      }

      if (first + 1 < block_count) {
        snprintf(line, sizeof(line), "B%02d Box%d x %3d", first + 2,
                 design_blocks[first + 1].box + 1, design_blocks[first + 1].picks);
        lcd_print_line(2, line);
      } else {
        lcd_print_line(2, "");
      }

     // snprintf(line, sizeof(line), "Pg %d/%d  B< A> *Back",
              // page + 1, page_count);
     // lcd_print_line(3, line);
      dirty = false;
    }

    char k = keypad_get_key();
    if (k == '*') return;
    else if (k == 'A' && page + 1 < page_count) { page++; dirty = true; }
    else if (k == 'B' && page > 0)               { page--; dirty = true; }
  }
}

void run_menu() {
  bool dirty = true;
  uint32_t t0 = millis();
  while ( !loom_running && ((millis() - t0) < TIMEOUT)) { 
    if (dirty) {
      lcd_print_line(0, "-- MENU --");
      lcd_print_line(1, "1 Current design");
      lcd_print_line(2, "2 New design");
     // lcd_print_line(3, "3 (soon)   *=Back");
      dirty = false;
    }

    char k = keypad_get_key();
    if (k == '*') return;

    else if (k == '1') {
      design_view();
      dirty = true;
    }
    else if (k == '2') {
      program_design();
      total_picks = design_total_picks();
    if (total_picks <= 0) {
        lcd_print_line(0, "DESIGN ERROR");
        lcd_print_line(1, "Using default");
        delay(1200);
        design_load_default();
        total_picks = design_total_picks(); 
      }
      current_pick_index    = 0;
      picks_woven           = 0;
      coil_charge           = false; 
      last_switch_state     = digitalRead(ENCODER_SWITCH);
      mark_run_state_dirty();
      update_outputs(current_pick_index);
      return;
    }
    // else if (k == '3') {
    //   ui_error("Coming soon");
    //   dirty = true;
    // }
  }
}

/* ============================ RUN OUTPUTS =========================== */
void lcd_show_status(int pattern_index) {
  char line[LCD_COLS + 1];
  int box = get_pick(pattern_index).box;
  char box_str[LCD_COLS + 1];
  snprintf(box_str, sizeof(box_str), "BOX %d", box);
   snprintf(line, sizeof(line), "%-18s%s", box_str, loom_running ? "R*" : "S*");
  lcd_print_line(0, line);

  snprintf(line, sizeof(line), "SET  %3d/%-3d",
        get_pick(pattern_index).set_pos, get_pick(pattern_index).set_len);
  lcd_print_line(1, line);

  snprintf(line, sizeof(line), "PICK %3d/%-3d",
           pattern_index + 1, total_picks);
  lcd_print_line(2, line);


  int remaining_in_block = get_pick(pattern_index).set_len - get_pick(pattern_index).set_pos;
  int next_index = wrap_pick(pattern_index + remaining_in_block + 1);
  int next_box   = get_pick(next_index).box;
  int next_len   = get_pick(next_index).set_len;
  snprintf(line, sizeof(line), "NEXT BOX %d : %d", next_box, next_len);
  lcd_print_line(3, line);
}
#endif  // !USE_LCD_16X2
void coil_pulse(uint8_t pin)   { digitalWrite(pin, HIGH); }
void coil_release(uint8_t pin) { digitalWrite(pin, LOW);  }

void coil_apply_transition(int from_box, int to_box) {
  
  int lo = from_box < to_box ? from_box : to_box;
  int hi = from_box < to_box ? to_box   : from_box;

  bool pulse_a = false, pulse_b = false;
  if (lo == 1 && hi == 2)
 {
    pulse_a = true;  
  //  pulse_b = false;
  }
  else if (lo == 1 && hi == 3)
  {
    pulse_b = true;
  }
  else if (lo == 2 && hi == 3) 
  {
    pulse_a = true;  
    pulse_b = true;  
  }
  else if (lo == 3 && hi == 4) 
  {
    pulse_a = true;
    //pulse_b = true;
  }
  else if  ( lo == 2 && hi == 4 )
  {
    pulse_b = true;
  }
  else if (lo == 1 && hi == 4)
  {
    pulse_a = true;
    pulse_b = true;
  }
  else
  { 
    pulse_a = false; 
    pulse_b = false; 
  } // undefined jump: no pulse

  if (pulse_a) 
    coil_pulse(LED_A); 

  
  if (pulse_b) 
    coil_pulse(LED_B); 

}

void update_outputs(int pattern_index) {
  int box_number =  get_pick(pattern_index).box;
  display_box_number(box_number);

  lcd_show_status(pattern_index);
}
void jog_pick(int delta) {
  if (total_picks <= 0) return;
  current_pick_index = wrap_pick(current_pick_index + delta);
  picks_woven += delta;
  if (picks_woven < 0) picks_woven = 0;
  mark_run_state_dirty();
  Serial.printf("[JOG %s] now at pick %d/%d (BOX %d)\n",
                delta < 0 ? "BACK" : "FWD ",
                current_pick_index + 1, total_picks,
                get_pick(current_pick_index).box);

  update_outputs(current_pick_index);
}

/* Jump to the start of the previous (-1) or next (+1) block in design_blocks[]. */
void jog_block(int delta_blocks) {
  if (block_count <= 0 || total_picks <= 0) return;

  int cur_blk = 0;
  int start = 0;
  for (int i = 0; i < block_count; i++) {
    int len = design_blocks[i].picks;
    if (current_pick_index < start + len) {
      cur_blk = i;
      break;
    }
    start += len;
  }

  int target_blk = cur_blk + delta_blocks;
  if (target_blk < 0) target_blk = block_count - 1;
  else if (target_blk >= block_count) target_blk = 0;
  int target_pick = 0;
  for (int i = 0; i < target_blk; i++) {
    target_pick += design_blocks[i].picks;
  }

  current_pick_index = target_pick;
  mark_run_state_dirty();
  Serial.printf("[JOG BLK %s] block %d/%d -> pick %d/%d (BOX %d)\n",
                delta_blocks < 0 ? "L" : "R",
                target_blk + 1, block_count,
                current_pick_index + 1, total_picks,
                get_pick(current_pick_index).box);

  update_outputs(current_pick_index);
}

/* ================================ SETUP ============================= */
void setup() {
  Serial.begin(115200);

  uint32_t t0 = millis();
  while (!Serial && millis() - t0 < 2000) { }

  pinMode(HB_LED, OUTPUT);
  hb_blink(3, 120);            // 3 flashes = setup() reached, code is running

  pinMode(LED_A, OUTPUT);
  pinMode(LED_B, OUTPUT);
  pinMode(ENCODER_SWITCH, INPUT);
  pinMode(BREAK_SENSOR, INPUT_PULLUP);
  encoder_irq_state = (digitalRead(ENCODER_SWITCH) == LOW) ? 1 : 0;
  attachInterrupt(digitalPinToInterrupt(ENCODER_SWITCH), encoder_isr, CHANGE);

  bcd_init();
  //lcd_init();
  if (!lcd_init()) {
    for (int i = 0; i < 10; i++) {
      display_box_number(8);  delay(250);
      display_box_number(-1); delay(250);
    }
  }
  //i2c_scan();                  // tells you the real LCD address
  //eeprom_self_test();          // confirms the 24C32 is present AND writable (catches WP tied high)
  bool storage_ok = false;
#if USE_RTC_STORAGE
  storage_ok = runstate_self_test();
  if (storage_ok) {
    lcd_print_line(0, "RTC OK");
    delay(1000);
  } else {
    lcd_print_line(0, "RTC FAILED");
  }
#else
  storage_ok = eeprom_self_test();
  if (!storage_ok) {
    lcd_print_line(0, "EEPROM FAILED");
  }
#endif
  if (!storage_ok) {
    // Blink '9' on the 7-segment display:
    for (int i = 0; i < 10; i++) {
      display_box_number(9);  delay(250);
      display_box_number(-1); delay(250);
    }
  }
 keypad_init();

  Serial.println("\n=================================================");
  Serial.println("              TilT LOOM ENGINE -v1                  ");
  Serial.println("===================================================");

  EEPROM.begin(DESIGN_STORAGE_BYTES);
  if (!design_load_flash()) {
    design_load_default();
    Serial.println("[FLASH] No valid saved design; using default");
  }

  total_picks = design_total_picks();
  if (total_picks <= 0) {
    lcd_print_line(0, "DESIGN ERROR");
    lcd_print_line(1, "Empty or too long");
    Serial.println("[FATAL] Design invalid. Halting.");
    while (true) { }
  }

  Serial.printf("[SYSTEM] Decompressed: %d picks loaded.\n", total_picks);
  //Serial.println("[KEYS] B=back  A=fwd  0=goto 1  #=menu\n");


  if (runstate_load_latest()) {
    if (current_pick_index < 0 || current_pick_index >= total_picks) {
#if USE_RTC_STORAGE
      Serial.println("[RTC] saved pick index doesn't fit this design; resetting to pick 1");
#else
      Serial.println("[EEPROM] saved pick index doesn't fit this design; resetting to pick 1");
#endif
       current_pick_index = 0;
      picks_woven        = 0;
      physical_box       = get_pick(current_pick_index).box;
      coil_charge        = false;
       Serial.printf("status of coil_change at boot %d\n",coil_charge);
    } else if (coil_charge) {
      current_pick_index = wrap_pick(current_pick_index - 1);
      if (picks_woven > 0) picks_woven--;
      physical_box = get_pick(current_pick_index).box;
      coil_charge  = false;
      Serial.printf("[RECOVERY] coil_charge=true at boot -- 1 pick back -> pick %d (BOX %d)\n",
                    current_pick_index + 1, physical_box);
      if (!runstate_save()) {
        mark_run_state_dirty();
      }
    }
  } else {
    current_pick_index = 0;
    picks_woven         = 0;
    physical_box       = get_pick(current_pick_index).box;
    coil_charge        = false;
  }
 // physical_box = get_pick(current_pick_index).box;
  machine_state          = ST_RUN;
  last_switch_state       = digitalRead(ENCODER_SWITCH);
  attachInterrupt(digitalPinToInterrupt(BREAK_SENSOR), break_isr, FALLING);
  mark_run_state_dirty();
  update_outputs(current_pick_index);

}

void loop() {
  
  // switch (machine_state) {
  //   case ST_RUN: hb_pattern(40, 960);  break;   // quick blip
  // }

switch (machine_state) {

  case ST_RUN: {
   // Serial.printf("[%lu ms][IRQ pre-key] encoder_irq_state=%d\n", (unsigned long)millis(), encoder_irq_state);
       hb_pattern(40, 960);
       if (loom_running) {
           uint32_t now = millis();
           noInterrupts();
           if ((int32_t)(now - last_encoder_edge_ms) >= LOOM_STOP_TIMEOUT_MS) {
                loom_running = false;
        }
        interrupts();
      }
      static bool last_shown_running = false;
      bool running_now = loom_running;
     if (running_now != last_shown_running) {
      last_shown_running = running_now;
      char rs = running_now ? 'R' : 'S';
    #if USE_LCD_16X2
      lcd_set_cursor(LCD_COLS - 1, 0);
      lcd_char(rs);
      lcd_cache[0][LCD_COLS - 1] = rs;
    #else
      lcd_set_cursor(LCD_COLS - 2, 0);
      lcd_char(rs);
      lcd_cache[0][LCD_COLS - 2] = rs;
    #endif
}
      char k = !loom_running ? keypad_get_key_repeat() : 0;
    
      if (k == '#') {
          run_menu();
          noInterrupts();
          break_fell = false;
          interrupts();
          if (digitalRead(ENCODER_SWITCH) == HIGH) {
              coil_release(LED_A);
              coil_release(LED_B);
          if (coil_charge) {
                coil_charge = false;
                mark_run_state_dirty();
              }
            }
            last_switch_state     = digitalRead(ENCODER_SWITCH);
             Serial.printf("[SYSTEM] Menu closed -- resuming RUN at pick %d\n",
                    current_pick_index + 1);
             update_outputs(current_pick_index);
             break;
    }
    else if (k == 'B') { jog_pick(-1); break; }    // B = decrement pick
    else if (k == 'A') { jog_pick(+1); break; }    // A = increment pick
    else if (k == 'L') { jog_block(-1); break; }   // L = previous box block
    else if (k == 'R') { jog_block(+1); break; }   // R = next box block
    else if (k == '0') {
      current_pick_index    = 0;
      mark_run_state_dirty();
      Serial.println("[JOG] jumped to pick 1");
      update_outputs(current_pick_index);
      break;
    }
 
// Serial.printf("[%lu ms][IRQ pre-enc] encoder_irq_state=%d\n", (unsigned long)millis(), encoder_irq_state);
    
/* --- BREAK SENSOR: falling edge (HIGH -> LOW) -> 1 pick back --- */
   
  bool break_trig = false;
  noInterrupts();
  break_trig = break_fell;
  break_fell = false;
  interrupts();

  if (break_trig) {
      jog_pick(-1);
  }
  volatile bool cur = (digitalRead(ENCODER_SWITCH) == HIGH);
  if (last_switch_state == true && cur == false) {
        //delay(30);                                  // crude debounce
  if (digitalRead(ENCODER_SWITCH) == LOW) {
        Serial.printf(" High to low\n");
        coil_discharge_pending = false;
       // int completed_index = current_pick_index;
       // int completed_box = get_pick(completed_index).box;
        //bool block_complete =
      // get_pick(completed_index).set_pos == get_pick(completed_index).set_len;

        if (get_pick(current_pick_index).box == physical_box) {
          current_pick_index = wrap_pick(current_pick_index + 1);
          picks_woven++;
        }
        mark_run_state_dirty(); 
        Serial.printf("Pick complete | %d/%d\n",
                      current_pick_index + 1, total_picks);
     //   if (block_complete) {
            int next_box = get_pick(current_pick_index).box;
            if (next_box != physical_box){
                 Serial.printf("box change\n");
                 coil_apply_transition(physical_box, next_box);
                 physical_box = next_box;
                 coil_charge = true;
                 Serial.printf("status of coil_change after coil on  %d\n",coil_charge);
           }
      //  }
        update_outputs(current_pick_index);
      }
    }  else if (last_switch_state == false && cur == true) {
        Serial.printf("low to High\n");
        coil_release(LED_A);
        coil_release(LED_B);
                if (coil_charge) {
          coil_charge = false;
          coil_discharge_pending = true;
          coil_discharge_ms = millis();
          Serial.printf("status of coil_change after coil off  %d\n", coil_charge);
        }
    }
    last_switch_state = cur;
    break;
  }
}
  if (coil_discharge_pending &&
      (uint32_t)(millis() - coil_discharge_ms) >= COIL_DISCHARGE_CONFIRM_MS) {
    coil_discharge_pending = false;
    mark_run_state_dirty();
    Serial.println("[COIL] discharge confirmed -> saving coil_charge=0");
  }
  static uint8_t eeprom_fail_count = 0;
  if (run_state_dirty && eeprom_fail_count < 5) {
    if (runstate_save()) {
      run_state_dirty = false;
      eeprom_fail_count = 0;
    } else if (++eeprom_fail_count >= 5) {
      run_state_dirty = false;
#if USE_RTC_STORAGE
      Serial.println("[RTC] 5 consecutive save failures; giving up");
#else
      Serial.println("[EEPROM] 5 consecutive save failures; giving up");
#endif
    }
  }
}
