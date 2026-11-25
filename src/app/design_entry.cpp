/* Operator design entry and review screens, split out of the sketch.
 * Reads and writes the design_spec / spec_count globals declared in
 * dropbox_state.h and draws through the lcd_* and keypad HAL. */

#include <Arduino.h>
#include <stdio.h>

#include "../../include/dropbox_state.h"
#include "../../include/features/display/lcd_driver.h"
#include "../../include/features/display/bcd_display.h"
#include "../../include/features/coils/coil_handling.h"
#include "../../include/features/storage/storage_api.h"
#include "../../include/features/diagnostics/log_serial.h"

/* Mirror sketch Serial prints into the web /logs ring. */
#define Serial logSerial

/** Numeric value of the typed digits (blank field reads as 0). */
static int design_field_value(const char field[4])
{
	int value = 0;
	for (int i = 0; i < 4 && field[i] != ' '; i++)
		value = value * 10 + (field[i] - '0');
	return value;
}

/** Number of digits typed so far. */
static uint8_t design_field_end(const char field[4])
{
	uint8_t end = 0;
	while (end < 4 && field[end] != ' ')
		end++;
	return end;
}

static void design_field_clear(char field[4])
{
	for (int i = 0; i < 4; i++)
		field[i] = ' ';
}

/** Load a stored pick count into the four cells, left aligned. */
static void design_field_set(char field[4], int value)
{
	char tmp[5];
	int len = 0;

	snprintf(tmp, sizeof(tmp), "%d", value);
	while (len < 4 && tmp[len] != '\0')
		len++;
	for (int i = 0; i < 4; i++)
		field[i] = i < len ? tmp[i] : ' ';
}

/** Fill one line of the design window. */
static void design_row_fill(LcdDesignRow *row, int block, int box,
			    const char picks[4])
{
	row->block = block;
	row->box = box;
	for (int i = 0; i < 4; i++)
		row->picks[i] = picks[i];
}

/* The operator can walk away with the working line still open; after this
 * much idle time an empty new design cancels back to the menu, while a
 * completed design auto-saves (unless the active line stops at box-only). */
#define DESIGN_ENTRY_TIMEOUT_MS 120000UL

/** Restore the previous design and show the cancelled banner. */
static void design_entry_cancel(const PackedBlock *previous_spec,
				int previous_count, bool timed_out)
{
	spec_count = previous_count;
	for (int i = 0; i < spec_count; i++)
		design_spec[i] = previous_spec[i];
	lcd_cursor_hide();
	Serial.println(
	    timed_out ? "[PROGRAM MODE] idle 2 min (empty) -- cancelled"
		      : "[PROGRAM MODE] cancelled -- previous design kept");
	lcd_show_design_cancelled(timed_out);
	delay(1500);
}

/** Collect a replacement pattern from the operator and save it.
 *  Returns false when the operator cancelled; the design is unchanged. */
bool program_design(int start_view)
{
	int view = -1; /* -1 = working block, else reviewed index */
	int new_box = 0;
	int edit_box = 0;
	bool box_focus = true;
	char field[4] = {' ', ' ', ' ', ' '};
	uint8_t cursor = 0;
	char pending[4] = {' ', ' ', ' ', ' '};
	int pending_box = 0;
	uint8_t pending_cursor = 0;
	bool pending_focus = true;
	bool dirty = true;
	char line[LCD_COLS + 1];
	uint32_t lastKeyMs = millis();

	int previous_count = spec_count;
	static PackedBlock previous_spec[MAX_BLOCKS];
	/*backupfirst - copyes the current design_spec[] into previous_spec
	  so pressing * to cancel restore the old design
	 */
	for (int i = 0; i < previous_count; i++)
		previous_spec[i] = design_spec[i];

	coil_release_active();
	display_box_number(-1);

	if (start_view >= 0 && start_view < spec_count) {
		/* Edit mode: open on the chosen block, same keys as entry. */
		view = start_view;
		edit_box = packed_block_box(&design_spec[view]);
		design_field_set(field, packed_block_picks(&design_spec[view]));
		box_focus = true;
		cursor = 0;
		Serial.println(
		    "\n[PROGRAM MODE] edit -- same keys as new design");
	} else {
		spec_count = 0;
		Serial.println("\n[PROGRAM MODE] 1-4=box  0-9=picks  "
			       "L/R=cursor+blk  #=ok  *=del/cancel");
	}

	while (true) {
		if (dirty) {
			LcdDesignRow above_row, below_row;
			const LcdDesignRow *above = NULL;
			const LcdDesignRow *below = NULL;
			uint8_t cursor_line = 0;

			if (spec_count == 0) {
				design_row_fill(&above_row, spec_count + 1,
						new_box, field);
				above = &above_row;
			} else if (view < 0) {
				char stored[4];

				design_field_set(
				    stored, packed_block_picks(
						&design_spec[spec_count - 1]));
				design_row_fill(
				    &above_row, spec_count,
				    packed_block_box(
					&design_spec[spec_count - 1]),
				    stored);
				design_row_fill(&below_row, spec_count + 1,
						new_box, field);
				above = &above_row;
				below = &below_row;
				cursor_line = 1;
			} else {
				design_row_fill(&above_row, view + 1, edit_box,
						field);
				above = &above_row;
				if (view + 1 < spec_count) {
					char stored[4];

					design_field_set(
					    stored,
					    packed_block_picks(
						&design_spec[view + 1]));
					design_row_fill(
					    &below_row, view + 2,
					    packed_block_box(
						&design_spec[view + 1]),
					    stored);
				} else {
					design_row_fill(&below_row,
							spec_count + 1,
							pending_box, pending);
				}
				below = &below_row;
			}
			lcd_show_design_rows(above, below, cursor_line,
					     box_focus, cursor);
			dirty = false;
		}

		char k = keypad_get_key();
		if (k == 0) {
			if ((uint32_t)(millis() - lastKeyMs) >=
			    DESIGN_ENTRY_TIMEOUT_MS) {
				const int picks = design_field_value(field);
				const bool pending_box_only =
				    view >= 0 && pending_box != 0 &&
				    design_field_value(pending) == 0;
				const bool box_only =
				    ((view < 0 ? new_box != 0 : true) &&
				     picks == 0) ||
				    pending_box_only;

				if (spec_count == 0 && new_box == 0 &&
				    picks == 0) {
					design_entry_cancel(previous_spec,
							    previous_count,
							    true);
					return false;
				}
				if (box_only) {
					delay(1);
					continue;
				}
				/* Keep the block still on screen if it is
				 * valid, then leave through the normal save
				 * path. */
				if (!box_focus) {
					const int stored =
					    view >= 0 ? packed_block_picks(
							    &design_spec[view])
						      : 0;

					if (picks > 0 &&
					    picks <= MAX_PICKS_PER_BLOCK &&
					    (view >= 0 ||
					     (new_box >= 1 && new_box <= 4 &&
					      spec_count < MAX_BLOCKS)) &&
					    design_total_picks() - stored +
						    picks <=
						MAX_PICKS_TOTAL) {
						if (view >= 0) {
							packed_block_set_box(
							    &design_spec[view],
							    (uint8_t)edit_box);
							packed_block_set_picks(
							    &design_spec[view],
							    (uint16_t)picks);
						} else {
							packed_block_set_box(
							    &design_spec
								[spec_count],
							    (uint8_t)new_box);
							packed_block_set_picks(
							    &design_spec
								[spec_count],
							    (uint16_t)picks);
							spec_count++;
						}
					}
				}
				if (spec_count > 0) {
					Serial.println("[PROGRAM MODE] idle 2 "
						       "min -- saving");
					break;
				}
			}
			delay(1);
			continue;
		}
		lastKeyMs = millis();

		/* A/B step between the block lines; the working line's
		 * unfinished digits wait in pending while the list is open. */
		if (k == 'A' || k == 'B') {
			const int target = (view >= 0 ? view : spec_count) +
					   (k == 'B' ? 1 : -1);

			if (k == 'A') {
				if (target >= 0) {
					if (view < 0) {
						pending_box = new_box;
						pending_cursor = cursor;
						pending_focus = box_focus;
						for (int i = 0; i < 4; i++)
							pending[i] = field[i];
					}
					view = target;
					edit_box = packed_block_box(
					    &design_spec[view]);
					design_field_set(
					    field, packed_block_picks(
						       &design_spec[view]));
					cursor = 0;
					box_focus = true;
					dirty = true;
				}
			} else if (view >= 0) {
				if (target < spec_count) {
					view = target;
					edit_box = packed_block_box(
					    &design_spec[view]);
					design_field_set(
					    field, packed_block_picks(
						       &design_spec[view]));
					cursor = 0;
					box_focus = true;
				} else {
					view = -1;
					new_box = pending_box;
					cursor = 0;
					box_focus = true;
					for (int i = 0; i < 4; i++)
						field[i] = pending[i];
				}
				dirty = true;
			}
			continue;
		}

		if (box_focus) {
			if (k >= '1' && k <= '4') {
				if (view >= 0)
					edit_box = k - '0';
				else
					new_box = k - '0';
				box_focus = false;
				cursor = 0;
				dirty = true;
			} else if (k == '#') {
				if (view >= 0) {
					box_focus = false;
					cursor = 0;
					dirty = true;
				} else if (new_box != 0) {
					if (design_field_value(field) == 0)
						ui_error("Picks must be > 0");
					box_focus = false;
					cursor = 0;
					dirty = true;
				} else if (spec_count == 0) {
					ui_error("EMPTY - add a block");
					dirty = true;
				} else {
					break;
				}
			} else if (k == 'L') {
				int prev = (view >= 0 ? view : spec_count) - 1;

				if (prev >= 0) {
					if (view < 0) {
						pending_box = new_box;
						pending_cursor = cursor;
						pending_focus = box_focus;
						for (int i = 0; i < 4; i++)
							pending[i] = field[i];
					}
					view = prev;
					edit_box = packed_block_box(
					    &design_spec[view]);
					design_field_set(
					    field, packed_block_picks(
						       &design_spec[view]));
					uint8_t end = design_field_end(field);

					cursor = end > 0 ? end - 1 : 0;
					box_focus = false;
					dirty = true;
				}
			} else if (k == 'R') {
				if (view >= 0 || new_box != 0) {
					box_focus = false;
					cursor = 0;
					dirty = true;
				}
			} else if (k == '*') {
				if (view >= 0) {
					view = -1;
					new_box = pending_box;
					cursor = pending_cursor;
					box_focus = pending_focus;
					for (int i = 0; i < 4; i++)
						field[i] = pending[i];
				} else if (new_box != 0) {
					new_box = 0;
				} else {
					design_entry_cancel(previous_spec,
							    previous_count,
							    false);
					return false;
				}
				dirty = true;
			} else if (k >= '0' && k <= '9') {
				ui_error("BOX must be 1-4");
				dirty = true;
			}
		} else {
			if (k >= '0' && k <= '9') {
				if (k == '0' && cursor == 0) {
					ui_error("Picks must be > 0");
				} else {
					field[cursor] = k;
					if (cursor < 3)
						cursor++;
				}
				dirty = true;
			} else if (k == 'L') {
				if (cursor > 0)
					cursor--;
				else
					box_focus = true;
				dirty = true;
			} else if (k == 'R') {
				uint8_t end = design_field_end(field);

				if (cursor + 1 < end && cursor < 3) {
					cursor++;
					dirty = true;
				} else if (view >= 0) {
					if (view + 1 < spec_count) {
						view++;
						edit_box = packed_block_box(
						    &design_spec[view]);
						design_field_set(
						    field,
						    packed_block_picks(
							&design_spec[view]));
						end = design_field_end(field);
						cursor = end > 0 ? end - 1 : 0;
						box_focus = false;
					} else {
						view = -1;
						new_box = pending_box;
						cursor = pending_cursor;
						box_focus = pending_focus;
						for (int i = 0; i < 4; i++)
							field[i] = pending[i];
					}
					dirty = true;
				}
			} else if (k == '#') {
				int picks = design_field_value(field);
				int stored =
				    view >= 0
					? packed_block_picks(&design_spec[view])
					: 0;

				if (view < 0 && (new_box < 1 || new_box > 4)) {
					ui_error("BOX must be 1-4");
					box_focus = true;
				} else if (picks == 0) {
					ui_error("Picks must be > 0");
				} else if (picks > MAX_PICKS_PER_BLOCK) {
					snprintf(line, sizeof(line),
						 "Max %d picks",
						 MAX_PICKS_PER_BLOCK);
					ui_error(line);
				} else if (view < 0 &&
					   spec_count >= MAX_BLOCKS) {
					ui_error("Block limit reached");
				} else if (design_total_picks() - stored +
					       picks >
					   MAX_PICKS_TOTAL) {
					snprintf(line, sizeof(line),
						 "Over %d pick limit",
						 MAX_PICKS_TOTAL);
					ui_error(line);
				} else if (view >= 0) {
					packed_block_set_box(&design_spec[view],
							     (uint8_t)edit_box);
					packed_block_set_picks(
					    &design_spec[view],
					    (uint16_t)picks);
					Serial.printf(
					    "  updated Blk %2d : BOX %d x %d\n",
					    view + 1, edit_box, picks);
					if (view + 1 < spec_count) {
						view++;
						edit_box = packed_block_box(
						    &design_spec[view]);
						design_field_set(
						    field,
						    packed_block_picks(
							&design_spec[view]));
					} else {
						view = -1;
						new_box = pending_box;
						for (int i = 0; i < 4; i++)
							field[i] = pending[i];
					}
					cursor = 0;
					box_focus = true;
				} else {
					packed_block_set_box(
					    &design_spec[spec_count],
					    (uint8_t)new_box);
					packed_block_set_picks(
					    &design_spec[spec_count],
					    (uint16_t)picks);
					spec_count++;
					Serial.printf(
					    "  stored Blk %2d : BOX %d x %d\n",
					    spec_count, new_box, picks);
					design_field_clear(field);
					cursor = 0;
					new_box = 0;
					box_focus = true;
				}
				dirty = true;
			} else if (k == '*') {
				const uint8_t end = design_field_end(field);

				if (end > 0) {
					/* Delete only the digit under the
					 * cursor; the digits to its right close
					 * the gap. */
					if (cursor >= end)
						cursor = end - 1;
					for (uint8_t i = cursor; i < 3; i++)
						field[i] = field[i + 1];
					field[3] = ' ';
					if (cursor > 0 &&
					    cursor >= design_field_end(field))
						cursor--;
				} else if (view >= 0) {
					view = -1;
					new_box = pending_box;
					cursor = pending_cursor;
					box_focus = pending_focus;
					for (int i = 0; i < 4; i++)
						field[i] = pending[i];
				} else {
					box_focus = true;
				}
				dirty = true;
			}
		}
	}

	lcd_cursor_hide();
	design_print_serial();
	bool saved = design_save_flash();
	lcd_show_design_loaded(spec_count, design_total_picks());
	if (!saved)
		ui_error("FLASH SAVE FAILED");
	delay(2000);
	return true;
}

/** Show the active design one block per step; OK edits the top block. */
void design_view()
{
	int page = 0;
	int page_count = spec_count > 0 ? spec_count : 1;
	bool dirty = true;

	while (true) {
		if (dirty) {
			const int first = page;
			const PackedBlock *block1 =
			    first < spec_count ? &design_spec[first] : NULL;
			const PackedBlock *block2 =
			    first + 1 < spec_count ? &design_spec[first + 1]
						   : NULL;
			lcd_show_design_page(block1, first + 1, block2,
					     first + 2);
			dirty = false;
		}

		char k = keypad_get_key();
		if (k == 0) {
			delay(1);
			continue;
		}
		if (k == '*') {
			return;
		} else if (k == '#' && spec_count > 0) {
			program_design(page);
			decompress_pattern();
			if (current_pick_index >= total_picks)
				current_pick_index = 0;
			page_count = spec_count > 0 ? spec_count : 1;
			if (page >= page_count)
				page = page_count - 1;
			dirty = true;
		} else if (k == 'B' && page + 1 < page_count) {
			page++;
			dirty = true;
		} else if (k == 'A' && page > 0) {
			page--;
			dirty = true;
		}
	}
}
