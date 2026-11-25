/* Host harness: builds the pick-math slice of dropbox.ino on a PC.
 *
 * The sliced functions assume the rest of the firmware is around them, so this
 * file supplies their world: the design tables, a Serial that only counts, and
 * machine calls (display refresh, run-state dirty flag) that record instead of
 * act. It deliberately contains no logic of its own beyond recording.
 */
#include "dropbox_host_sketch.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern "C" {

/* Mirrors the definitions at dropbox.ino:49-67; extract_sketch_logic.py checks
 * each declaration against include/dropbox_state.h. */
PackedBlock design_spec[MAX_BLOCKS];
int spec_count = 0;
uint32_t shuttle_block_start[MAX_BLOCKS + 1];
int total_picks = 0;
int current_pick_index = 0;
long picks_woven = 0;
int virtual_crank_angle = 0;
bool pick_incremented_flag = false;

int host_output_calls = 0;
int host_output_last_index = -1;
int host_dirty_calls = 0;
int host_serial_lines = 0;
}

/* Stand-in for the logSerial object: dropbox.ino:32 does `#define Serial
 * logSerial`, so the sliced Serial.printf() calls resolve here. */
struct HostSerial {
  void printf(const char *format, ...);
};

static HostSerial logSerial;

void HostSerial::printf(const char *format, ...) {
  char line[256];
  va_list args;
  va_start(args, format);
  vsnprintf(line, sizeof(line), format, args);
  va_end(args);
  ++host_serial_lines;
  if (getenv("DROPBOX_TEST_VERBOSE") != NULL) fputs(line, stdout);
}

#define Serial logSerial

/* The two machine calls the navigators make, recorded rather than performed. */
static void update_outputs(int pattern_index) {
  ++host_output_calls;
  host_output_last_index = pattern_index;
}

static void mark_run_state_dirty(void) { ++host_dirty_calls; }

/* The real thing, sliced verbatim from dropbox.ino. #line markers in this file
 * make any compiler error point back at the sketch. */
#include "dropbox_sketch_extracted.inc"

extern "C" {

/* jump_block() and jump_to_pick() are static in the sketch. */
void host_jump_block(int direction) { jump_block(direction); }
void host_jump_to_pick(int pick) { jump_to_pick(pick); }

void host_reset(void) {
  spec_count = 0;
  total_picks = 0;
  current_pick_index = 0;
  picks_woven = 0;
  virtual_crank_angle = 0;
  pick_incremented_flag = false;
  memset(design_spec, 0, sizeof(design_spec));
  memset(shuttle_block_start, 0, sizeof(shuttle_block_start));
  host_output_calls = 0;
  host_output_last_index = -1;
  host_dirty_calls = 0;
  host_serial_lines = 0;
}

void host_set_spec(const PatternBlock *blocks, int count) {
  if (count > MAX_BLOCKS) count = MAX_BLOCKS;
  spec_count = 0;
  for (int i = 0; i < count; ++i) {
    packed_block_set_box(&design_spec[spec_count], blocks[i].box);
    packed_block_set_picks(&design_spec[spec_count], blocks[i].picks);
    ++spec_count;
  }
}

bool host_load_design(const PatternBlock *blocks, int count) {
  host_set_spec(blocks, count);
  return decompress_pattern();
}
}
