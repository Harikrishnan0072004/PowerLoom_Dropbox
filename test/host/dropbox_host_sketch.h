/* Host-side surface of the pick math that lives in dropbox.ino.
 *
 * Nothing here runs on the board. The functions are sliced out of the sketch by
 * Tools/extract_sketch_logic.py at test time, so this header only has to keep
 * the declarations that slice is built against.
 *
 * Build and run: test/host/run_host_tests.sh
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "dropbox_types_generated.h" /* PatternBlock, sliced from the real header */
#include "feature_macros.h"          /* the real MAX_BLOCKS and MAX_PICKS_TOTAL */
#include "features/storage/packed_block.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Storage the sliced functions read and write. extract_sketch_logic.py compares
 * these against dropbox_state.h and fails the build on a type mismatch. */
extern PackedBlock design_spec[MAX_BLOCKS];
extern int spec_count;
extern uint32_t shuttle_block_start[MAX_BLOCKS + 1];
extern int total_picks;
extern int current_pick_index;
extern long picks_woven;
extern int virtual_crank_angle;
extern bool pick_incremented_flag;

/* The slice itself (dropbox.ino). */
int design_total_picks(void);
bool decompress_pattern(void);
bool design_pick_info(int index, uint8_t *box, uint16_t *set_pos,
                      uint16_t *set_len);
int wrap_pick(int i);
void jog_pick(int delta);
/* static in the sketch, so the harness re-exports them. */
void host_jump_block(int direction);
void host_jump_to_pick(int pick);

/* Counts of what the sliced code would have done to the machine. */
extern int host_output_calls;
extern int host_output_last_index;
extern int host_dirty_calls;
extern int host_serial_lines;

/* Test fixtures. */
void host_reset(void);
void host_set_spec(const PatternBlock *blocks, int count);
bool host_load_design(const PatternBlock *blocks, int count);

#ifdef __cplusplus
}
#endif
