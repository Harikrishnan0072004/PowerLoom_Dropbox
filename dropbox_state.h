#pragma once

#include <Arduino.h>
#include <stddef.h>
#include <stdint.h>
#include "feature_macros.h"
#include "board_config.h"

struct PatternBlock {
  int box;
  int picks;
};

struct DesignStorage {
  uint32_t magic;
  uint16_t version;
  uint16_t count;
  PatternBlock blocks[MAX_BLOCKS];
  uint32_t checksum;
};

struct RunStateRecord {
  uint32_t magic;
  uint32_t seq;
  int32_t pick_index;
  long picks_woven;
  uint8_t state;
  uint8_t _pad[3];
  uint32_t checksum;
};

enum MachineState { ST_RUN, ST_JAM };

extern const size_t DESIGN_STORAGE_BYTES;
extern PatternBlock design_spec[MAX_BLOCKS];
extern int spec_count;
extern int SHUTTLE_PATTERN[MAX_PICKS_TOTAL];
extern int SHUTTLE_SET_POS[MAX_PICKS_TOTAL];
extern int SHUTTLE_SET_LEN[MAX_PICKS_TOTAL];
extern int total_picks;
extern int current_pick_index;
extern long picks_woven;
extern bool last_switch_state;
extern int virtual_crank_angle;
extern bool pick_incremented_flag;
extern uint32_t ms_per_degree;
extern uint32_t last_degree_ms;
extern MachineState machine_state;

/** Return the human-readable name for a box number. */
const char *box_label(int box);
/** Initialize and scan the keypad matrix. */
void keypad_init();
/** Scan the keypad matrix once without debounce. */
char keypad_scan_raw();
/** Debounce keypad input and optionally emit repeat events. */
char keypad_read(bool allow_repeat);
/** Read one debounced key event without auto-repeat. */
char keypad_get_key();
/** Read one debounced key event with auto-repeat enabled. */
char keypad_get_key_repeat();
/** Block until a non-repeating debounced key press is received. */
char keypad_wait_key();
/** Copy the built-in pattern into the active design. */
void design_load_default();
/** Return the total number of picks in the active design. */
int design_total_picks();
/** Expand design blocks into per-pick arrays used by the run loop. */
bool decompress_pattern();
/** Wrap an arbitrary pick index into the active pattern's valid range. */
int wrap_pick(int i);
/** Print the active design to the serial console. */
void design_print_serial();
/** Display and log an operator input error. */
void ui_error(const char *msg);
/** Collect a replacement pattern from the operator and save it. */
void program_design();
/** Show the active design until the operator exits. */
void design_view();
/** Handle the operator menu for reviewing or replacing the design. */
void run_menu();
/** Refresh the displays for the selected pattern entry. */
void update_outputs(int pattern_index);
/** Move the selected pick and refresh persisted state. */
void jog_pick(int delta);

/** Initialize the selected board and application state. */
void setup();
/** Process one machine-control iteration. */
void loop();
