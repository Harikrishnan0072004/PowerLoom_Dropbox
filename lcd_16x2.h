#ifndef LCD_16X2_H
#define LCD_16X2_H

#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* ==================== 16x2 LCD HELPERS ============================== */

struct Lcd16EditRow {
  uint8_t box;    // 0 = '_' (unset), 1..4 = BOX 1..4
  char picks[4];  // '0'..'9' or '_'
};

static inline void lcd16_cursor_show(uint8_t col, uint8_t row) {
  lcd_set_cursor(col, row);
  lcd_command(0x0F);  // Display ON, cursor ON, blink ON
}

static inline void lcd16_cursor_hide() {
  lcd_command(0x0C);  // Display ON, cursor OFF
}

/* Compose one 16-column row: left text, right text, spaces between. */
static void lcd16_compose_row(char *line, const char *left, const char *right) {
  memset(line, ' ', LCD_COLS);
  line[LCD_COLS] = '\0';

  size_t l = strlen(left);
  if (l > LCD_COLS) l = LCD_COLS;
  memcpy(line, left, l);

  size_t r = strlen(right);
  if (r > LCD_COLS) r = LCD_COLS;
  memcpy(line + LCD_COLS - r, right, r);
}

static void lcd16_center_line(uint8_t row, const char *text) {
  int len = (int)strlen(text);
  int pad = (LCD_COLS - len) / 2;
  if (pad < 0) pad = 0;

  char line[LCD_COLS + 1];
  memset(line, ' ', LCD_COLS);
  line[LCD_COLS] = '\0';
  if (len > LCD_COLS - pad)
    memcpy(line + pad, text, (size_t)(LCD_COLS - pad));
  else
    memcpy(line + pad, text, (size_t)len);
  lcd_print_line(row, line);
}

void ui_error(const char *msg) {
  lcd16_cursor_hide();
  lcd_print_line(1, msg);
  Serial.printf("[INPUT REJECTED] %s\n", msg);
  delay(900);
}

/* ==================== 16x2 DESIGN VIEW ============================== */

static bool lcd16_edit_design(bool load_existing, int start_row);

static bool lcd16_design_view() {
  char line[LCD_COLS + 1];
  int page = 0;
  int page_count = (block_count + 1) / 2;
  if (page_count < 1) page_count = 1;
  bool dirty = true;

  while (true) {
    if (dirty) {
      int first = page * 2;
      if (first < block_count) {
        snprintf(line, sizeof(line), "S%d BOX%d - %d",
                 first + 1,
                 design_blocks[first].box + 1,
                 design_blocks[first].picks);
        lcd_print_line(0, line);
      } else {
        lcd_print_line(0, "");
      }

      if (first + 1 < block_count) {
        snprintf(line, sizeof(line), "S%d BOX%d - %d",
                 first + 2,
                 design_blocks[first + 1].box + 1,
                 design_blocks[first + 1].picks);
        lcd_print_line(1, line);
      } else {
        lcd_print_line(1, "");
      }
      dirty = false;
    }

    char k = keypad_get_key();
    if (k == '*') return false;
    else if (k == '#') {
      if (lcd16_edit_design(true, page * 2)) return true;
      page_count = (block_count + 1) / 2;
      if (page_count < 1) page_count = 1;
      if (page >= page_count) page = page_count - 1;
      dirty = true;
    }
    else if (k == 'A' && page > 0)               { page--; dirty = true; }
    else if (k == 'B' && page + 1 < page_count)  { page++; dirty = true; }
  }
}

void design_view() {
  (void)lcd16_design_view();
}

/* ==================== 16x2 INLINE DESIGN EDITOR ===================== */

static void lcd16_draw_edit_line(uint8_t row, int block_num, const Lcd16EditRow *r) {
  if (r == nullptr) {
    lcd_print_line(row, "");
    return;
  }
  char line[LCD_COLS + 1];
  char box_ch = (r->box >= 1 && r->box <= 4) ? (char)('0' + r->box) : '_';
  snprintf(line, sizeof(line), "S%d BOX%c[%.4s]", block_num, box_ch, r->picks);
  lcd_print_line(row, line);
}

static void lcd16_draw_edit_window(const Lcd16EditRow *rows, int row_count,
                                   int top_row, int cur_row,
                                   bool cursor_on_box, uint8_t cursor_index) {
  lcd16_draw_edit_line(0, top_row + 1, &rows[top_row]);
  if (top_row + 1 < row_count)
    lcd16_draw_edit_line(1, top_row + 2, &rows[top_row + 1]);
  else
    lcd16_draw_edit_line(1, top_row + 2, nullptr);

  uint8_t cursor_line = (uint8_t)(cur_row - top_row);
  int block_num = cur_row + 1;
  uint8_t digits = 1;
  for (int v = block_num; v >= 10; v /= 10) digits++;

  if (cursor_on_box) {
    lcd16_cursor_show((uint8_t)(5 + digits), cursor_line);
  } else {
    if (cursor_index > 3) cursor_index = 3;
    lcd16_cursor_show((uint8_t)(7 + digits + cursor_index), cursor_line);
  }
}

static bool lcd16_row_is_blank(const Lcd16EditRow &r) {
  if (r.box != 0) return false;
  for (int i = 0; i < 4; i++) {
    if (r.picks[i] != '_') return false;
  }
  return true;
}

static int lcd16_parse_picks(const Lcd16EditRow &r) {
  int value = 0;
  for (int i = 0; i < 4; i++) {
    if (r.picks[i] >= '0' && r.picks[i] <= '9') {
      value = value * 10 + (r.picks[i] - '0');
    }
  }
  return value;
}

static void lcd16_load_row_from_block(Lcd16EditRow &dst, const PatternBlock &src) {
  dst.box = (uint8_t)(src.box + 1);
  memset(dst.picks, '_', 4);
  char tmp[8];
  snprintf(tmp, sizeof(tmp), "%u", (unsigned)src.picks);
  for (int j = 0; j < 4 && tmp[j] != '\0'; j++) {
    dst.picks[j] = tmp[j];
  }
}

#define LCD16_EDIT_TIMEOUT_MS 180000UL  // 3 minutes inactivity auto-save

static bool lcd16_try_commit_rows(const Lcd16EditRow *rows, int row_count,
                                  int &cur_row, int &top_row,
                                  bool &cursor_on_box, uint8_t &cursor_index,
                                  bool show_errors) {
  int last_used = row_count - 1;
  while (last_used >= 0 && lcd16_row_is_blank(rows[last_used])) {
    last_used--;
  }

  if (last_used < 0) {
    if (show_errors) ui_error("EMPTY - add blk");
    return false;
  }

  for (int i = 0; i <= last_used; i++) {
    if (rows[i].box < 1 || rows[i].box > 4) {
      if (show_errors) {
        cur_row = i;
        if (cur_row < top_row) top_row = cur_row;
        else if (cur_row > top_row + 1) top_row = cur_row - 1;
        cursor_on_box = true;
        ui_error("BOX must be 1-4");
      }
      return false;
    }
    int p = lcd16_parse_picks(rows[i]);
    if (p <= 0 || p > MAX_PICKS_PER_BLOCK) {
      if (show_errors) {
        cur_row = i;
        if (cur_row < top_row) top_row = cur_row;
        else if (cur_row > top_row + 1) top_row = cur_row - 1;
        cursor_on_box = false;
        cursor_index = 0;
        ui_error("Picks must be >0");
      }
      return false;
    }
  }

  block_count = last_used + 1;
  for (int i = 0; i < block_count; i++) {
    design_blocks[i].box   = (uint16_t)(rows[i].box - 1);
    design_blocks[i].picks = (uint16_t)lcd16_parse_picks(rows[i]);
  }
  return true;
}

static bool lcd16_edit_design(bool load_existing, int start_row) {
  static Lcd16EditRow rows[MAX_BLOCKS];
  int previous_count = block_count;
  PatternBlock previous_spec[MAX_BLOCKS];
  for (int i = 0; i < previous_count; i++) previous_spec[i] = design_blocks[i];

  digitalWrite(COIL_A, LOW);
  digitalWrite(COIL_B, LOW);
  display_box_number(-1);

  int row_count = 0;
  if (load_existing && block_count > 0) {
    for (int i = 0; i < block_count && i < MAX_BLOCKS; i++) {
      lcd16_load_row_from_block(rows[row_count++], design_blocks[i]);
    }
    if (row_count < MAX_BLOCKS) {
      rows[row_count].box = 0;
      memset(rows[row_count].picks, '_', 4);
      row_count++;
    }
  } else {
    row_count = 1;
    rows[0].box = 0;
    memset(rows[0].picks, '_', 4);
  }

  int cur_row = start_row;
  if (cur_row < 0) cur_row = 0;
  if (cur_row >= row_count) cur_row = row_count - 1;
  int top_row = cur_row;
  if (top_row + 1 >= row_count && top_row > 0) top_row--;

  bool cursor_on_box = true;
  uint8_t cursor_index = 0;
  bool dirty = true;
  uint32_t last_activity_ms = millis();

  Serial.println("\n[PROGRAM MODE 16x2] L/R=cursor  A/B=row  1-4=box  0-9=picks  #=save  *=clr/cancel");

  while (true) {
    if (dirty) {
      lcd16_draw_edit_window(rows, row_count, top_row, cur_row,
                             cursor_on_box, cursor_index);
      dirty = false;
    }

    if ((uint32_t)(millis() - last_activity_ms) >= LCD16_EDIT_TIMEOUT_MS) {
      if (lcd16_try_commit_rows(rows, row_count, cur_row, top_row,
                                cursor_on_box, cursor_index, false)) {
        Serial.println("[PROGRAM MODE 16x2] 3-min inactivity -- auto-saving entered design");
        break;
      }
      lcd16_cursor_hide();
      block_count = previous_count;
      for (int i = 0; i < block_count; i++) design_blocks[i] = previous_spec[i];
      Serial.println("[PROGRAM MODE 16x2] 3-min timeout with no valid design -- cancelled");
      lcd_print_line(0, "CANCELLED");
      lcd_print_line(1, "Timeout cancel");
      delay(900);
      return false;
    }

    char k = keypad_get_key();
    if (k == 0) continue;
    last_activity_ms = millis();

    if (k == 'L') {
      if (!cursor_on_box) {
        if (cursor_index > 0) cursor_index--;
        else cursor_on_box = true;
        dirty = true;
      }
    } else if (k == 'R') {
      if (cursor_on_box) {
        cursor_on_box = false;
        cursor_index = 0;
        dirty = true;
      } else if (cursor_index < 3) {
        cursor_index++;
        dirty = true;
      }
    } else if (k == 'A') {
      if (cur_row > 0) {
        cur_row--;
        if (cur_row < top_row) top_row = cur_row;
        dirty = true;
      }
    } else if (k == 'B') {
      if (cur_row + 1 < row_count) {
        cur_row++;
        if (cur_row > top_row + 1) top_row = cur_row - 1;
        dirty = true;
      } else if (row_count < MAX_BLOCKS) {
        if (lcd16_row_is_blank(rows[cur_row])) {
          ui_error("Fill row first");
        } else {
          rows[row_count].box = 0;
          memset(rows[row_count].picks, '_', 4);
          row_count++;
          cur_row++;
          if (cur_row > top_row + 1) top_row = cur_row - 1;
          cursor_on_box = true;
          cursor_index = 0;
        }
        dirty = true;
      } else {
        ui_error("Block limit");
        dirty = true;
      }
    } else if (k >= '0' && k <= '9') {
      if (cursor_on_box) {
        if (k >= '1' && k <= '4') {
          rows[cur_row].box = (uint8_t)(k - '0');
          cursor_on_box = false;
          cursor_index = 0;
        } else {
          ui_error("BOX must be 1-4");
        }
      } else {
        rows[cur_row].picks[cursor_index] = k;
        if (cursor_index < 3) cursor_index++;
      }
      dirty = true;
    } else if (k == '*') {
      if (!lcd16_row_is_blank(rows[cur_row])) {
        if (cursor_on_box) {
          if (rows[cur_row].box != 0) {
            rows[cur_row].box = 0;
          } else {
            for (int i = 3; i >= 0; i--) {
              if (rows[cur_row].picks[i] != '_') {
                rows[cur_row].picks[i] = '_';
                cursor_on_box = false;
                cursor_index = (uint8_t)i;
                break;
              }
            }
          }
        } else if (rows[cur_row].picks[cursor_index] != '_') {
          rows[cur_row].picks[cursor_index] = '_';
        } else {
          bool cleared_pick = false;
          for (int i = (int)cursor_index - 1; i >= 0; i--) {
            if (rows[cur_row].picks[i] != '_') {
              rows[cur_row].picks[i] = '_';
              cursor_index = (uint8_t)i;
              cleared_pick = true;
              break;
            }
          }
          if (!cleared_pick) {
            for (int i = 3; i >= 0; i--) {
              if (rows[cur_row].picks[i] != '_') {
                rows[cur_row].picks[i] = '_';
                cursor_index = (uint8_t)i;
                cleared_pick = true;
                break;
              }
            }
          }
          if (!cleared_pick && rows[cur_row].box != 0) {
            rows[cur_row].box = 0;
            cursor_on_box = true;
            cursor_index = 0;
          }
        }
        while (row_count > 1 &&
               lcd16_row_is_blank(rows[row_count - 1]) &&
               lcd16_row_is_blank(rows[row_count - 2])) {
          row_count--;
        }
        if (cur_row >= row_count) cur_row = row_count - 1;
        if (top_row > cur_row) top_row = cur_row;
        dirty = true;
      } else {
        lcd16_cursor_hide();
        block_count = previous_count;
        for (int i = 0; i < block_count; i++) design_blocks[i] = previous_spec[i];
        Serial.println("[PROGRAM MODE] cancelled -- previous design kept");
        lcd_print_line(0, "CANCELLED");
        lcd_print_line(1, "Prev design kept");
        delay(900);
        return false;
      }
    } else if (k == '#') {
      bool on_last_blank = (cur_row == row_count - 1) && lcd16_row_is_blank(rows[cur_row]);
      if (!on_last_blank) {
        if (rows[cur_row].box < 1 || rows[cur_row].box > 4) {
          cursor_on_box = true;
          ui_error("BOX must be 1-4");
          dirty = true;
          continue;
        }
        int p = lcd16_parse_picks(rows[cur_row]);
        if (p <= 0 || p > MAX_PICKS_PER_BLOCK) {
          cursor_on_box = false;
          cursor_index = 0;
          ui_error("Picks must be >0");
          dirty = true;
          continue;
        }
        if (cur_row + 1 < row_count) {
          cur_row++;
          if (cur_row > top_row + 1) top_row = cur_row - 1;
          cursor_on_box = true;
          cursor_index = 0;
        } else if (row_count < MAX_BLOCKS) {
          rows[row_count].box = 0;
          memset(rows[row_count].picks, '_', 4);
          row_count++;
          cur_row++;
          if (cur_row > top_row + 1) top_row = cur_row - 1;
          cursor_on_box = true;
          cursor_index = 0;
        } else {
          ui_error("Block limit");
        }
        dirty = true;
        continue;
      }

      if (!lcd16_try_commit_rows(rows, row_count, cur_row, top_row,
                                 cursor_on_box, cursor_index, true)) {
        dirty = true;
        continue;
      }
      break;
    }
  }

  lcd16_cursor_hide();

  bool design_changed = (block_count != previous_count);
  if (!design_changed) {
    for (int i = 0; i < block_count; i++) {
      if (design_blocks[i].box != previous_spec[i].box ||
          design_blocks[i].picks != previous_spec[i].picks) {
        design_changed = true;
        break;
      }
    }
  }

  if (!design_changed) {
    Serial.println("[PROGRAM MODE] no changes -- keeping current pick");
    lcd_print_line(0, "NO CHANGES");
    lcd_print_line(1, "Pick kept");
    delay(900);
    return false;
  }

  design_print_serial();

  bool saved = design_save_flash();
  if (!saved) {
    ui_error("FLASH SAVE FAIL");
  }

  char line[LCD_COLS + 1];
  lcd_print_line(0, "DESIGN LOADED");
  snprintf(line, sizeof(line), "S%d  P%d", block_count, design_total_picks());
  lcd_print_line(1, line);
  delay(900);

  if (saved) {
    lcd16_center_line(0, "");
    lcd16_center_line(1, "\x01 DESIGN SAVED");
    delay(800);
  }
  return true;
}

void program_design() {
  (void)lcd16_edit_design(false, 0);
}

/* ==================== 16x2 MENU ===================================== */

static void lcd16_draw_menu(int selected) {
  static const char *const labels[2] = { "1 Design view", "2 New design" };
  char line[LCD_COLS + 1];
  for (int row = 0; row < LCD_ROWS; row++) {
    snprintf(line, sizeof(line), "%c%s",
             row == selected ? '>' : ' ',
             labels[row]);
    lcd_print_line((uint8_t)row, line);
  }
}

void run_menu() {
  int selected = 0;
  bool dirty = true;
  uint32_t t0 = millis();

  while (!loom_running && ((millis() - t0) < TIMEOUT)) {
    if (dirty) {
      lcd16_draw_menu(selected);
      dirty = false;
    }

    char k = keypad_get_key();
    if (k == 0) continue;
    t0 = millis();

    bool design_updated = false;
    if (k == '*') {
      return;
    } else if (k == 'A' || k == 'B') {
      selected = (selected + 1) % 2;
      dirty = true;
    } else if (k == '1' || (k == '#' && selected == 0)) {
      design_updated = lcd16_design_view();
      if (!design_updated) {
        t0 = millis();
        dirty = true;
      }
    } else if (k == '2' || (k == '#' && selected == 1)) {
      design_updated = lcd16_edit_design(false, 0);
      if (!design_updated) {
        t0 = millis();
        dirty = true;
      }
    } 
    // else if (k == '3') {
    //   ui_error("Coming soon");
    //   t0 = millis();
    //   dirty = true;
    // }

    if (design_updated) {
      total_picks = design_total_picks();
      if (total_picks <= 0) {
        lcd_print_line(0, "DESIGN ERROR");
        lcd_print_line(1, "Using default");
        delay(1200);
        design_load_default();
        total_picks = design_total_picks();
      }
      current_pick_index = 0;
      picks_woven        = 0;
     physical_box       = get_pick(current_pick_index).box;
      coil_charge        = false;
      last_switch_state  = digitalRead(ENCODER_SWITCH);
      mark_run_state_dirty();
      update_outputs(current_pick_index);
      return;
    }
  }
}

/* ==================== 16x2 RUN STATUS SCREEN ======================== */

void lcd_show_status(int pattern_index) {
  if (pattern_index < 0 || pattern_index >= total_picks) {
    lcd_clear();
    lcd_print_line(0, "INVALID PICK");
    return;
  }

  PickEntry cur = get_pick(pattern_index);
  char line[LCD_COLS + 1];
  char left[LCD_COLS + 1];

  snprintf(left, sizeof(left), "B:%d(%d/%d)", cur.box, cur.set_pos, cur.set_len);
  lcd16_compose_row(line, left, loom_running ? "R" : "S");
  lcd_print_line(0, line);

  int remaining_in_block = cur.set_len - cur.set_pos;
  int next_index = wrap_pick(pattern_index + remaining_in_block + 1);
  int next_box = get_pick(next_index).box;

  snprintf(line, sizeof(line), "T:(%d/%d)", pattern_index + 1, total_picks);
  int used = (int)strlen(line);
  if (used > LCD_COLS - 1) used = LCD_COLS - 1;
  for (int i = used; i < LCD_COLS - 1; i++) line[i] = ' ';
  line[LCD_COLS - 1] = (char)('0' + next_box);
  line[LCD_COLS] = '\0';
  lcd_print_line(1, line);
}

#endif  // LCD_16X2_H
