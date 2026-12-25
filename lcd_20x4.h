 // ... your 20x4 functions ...
#pragma once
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