/* Pick-math unit cases for dropbox.ino, run on a PC.
 *
 * Under test: the real function bodies sliced out of the sketch at build time
 * by Tools/extract_sketch_logic.py (design_total_picks, decompress_pattern,
 * wrap_pick, jog_pick, jump_block, jump_to_pick). Serial, the display refresh
 * and the run-state flag are recorded by the harness, never performed.
 *
 * Ids are short (PICK-01) in the code so the case-numbered comment blocks stay
 * the only place the full UT-C-PICK-nn form appears.
 */
#include "dropbox_host_sketch.h"

#include <limits.h>
#include <stdio.h>

/* A seven-pick design: two picks in BOX 1, three in BOX 2, two in BOX 4.
 * Block starts are indices 0, 2 and 5. */
static const PatternBlock kSeven[] = {{1, 2}, {2, 3}, {4, 2}};

static int g_checks = 0;
static int g_failures = 0;

static void expect_eq(const char *id, const char *what, long got, long want) {
  ++g_checks;
  if (got != want) {
    ++g_failures;
    printf("  FAIL %s: %s -- expected %ld, got %ld\n", id, what, want, got);
  }
}

static void expect_pick_info(const char *id, int index, int want_box,
                             int want_pos, int want_len) {
  uint8_t box = 0;
  uint16_t pos = 0;
  uint16_t len = 0;
  expect_eq(id, "pick info valid",
            design_pick_info(index, &box, &pos, &len), 1);
  expect_eq(id, "pick info box", box, want_box);
  expect_eq(id, "pick info position", pos, want_pos);
  expect_eq(id, "pick info length", len, want_len);
}

static int make_blocks_for_total(PatternBlock *blocks, int total) {
  int count = 0;
  while (total > 0 && count < MAX_BLOCKS) {
    const int picks =
        total > MAX_PICKS_PER_BLOCK ? MAX_PICKS_PER_BLOCK : total;
    blocks[count].box = (count % 2) + 1;
    blocks[count].picks = (uint16_t)picks;
    total -= picks;
    ++count;
  }
  return total == 0 ? count : 0;
}

/* ------------------------------------------------------------------ wrap */

/* UT-C-PICK-01
 * 目的 Purpose : stepping back from the very first pick lands on the last
 *                pick, so PREWIND cannot drive the index negative.
 * 输入 Input   : total_picks = 5; wrap_pick(-1)
 * 期望 Expect  : returns 4 (0-based last pick). Anything < 0 or > 4 fails.
 * 断言 Assert  : expect_eq("PICK-01", "wrap_pick(-1)", wrap_pick(-1), 4) */
static void ut_pick_01(void) {
  total_picks = 5;
  expect_eq("PICK-01", "wrap_pick(-1)", wrap_pick(-1), 4);
}

/* UT-C-PICK-02
 * 目的 Purpose : forward wrap, exact multiples and the exact boundary all land
 *                inside the pattern.
 * 输入 Input   : total_picks = 5; wrap_pick(4), (5), (7), (10), (-5)
 * 期望 Expect  : 4, 0, 2, 0, 0 -- index 5 is the same pick as index 0, and a
 *                full cycle in either direction returns to the start.
 * 断言 Assert  : five expect_eq calls below */
static void ut_pick_02(void) {
  total_picks = 5;
  expect_eq("PICK-02", "wrap_pick(4)", wrap_pick(4), 4);
  expect_eq("PICK-02", "wrap_pick(5)", wrap_pick(5), 0);
  expect_eq("PICK-02", "wrap_pick(7)", wrap_pick(7), 2);
  expect_eq("PICK-02", "wrap_pick(10)", wrap_pick(10), 0);
  expect_eq("PICK-02", "wrap_pick(-5)", wrap_pick(-5), 0);
}

/* UT-C-PICK-03
 * 目的 Purpose : the most negative int cannot escape the guard. C leaves
 *                INT_MIN % n implementation-defined in shape but the sign of
 *                the remainder follows the dividend, so the +total_picks fix-up
 *                is what keeps the index legal.
 * 输入 Input   : total_picks = 7; wrap_pick(INT_MIN)
 * 期望 Expect  : INT_MIN % 7 == -2, so the result is 5 -- and always in 0..6.
 * 断言 Assert  : expect_eq("PICK-03", "wrap_pick(INT_MIN)", ..., 5) */
static void ut_pick_03(void) {
  total_picks = 7;
  expect_eq("PICK-03", "INT_MIN % 7 sign", (long)(INT_MIN % 7), -2);
  expect_eq("PICK-03", "wrap_pick(INT_MIN)", wrap_pick(INT_MIN), 5);
}

/* UT-C-PICK-04
 * 目的 Purpose : an unexpanded design must not divide by zero.
 * 输入 Input   : total_picks = 0; wrap_pick(-3), (0), (999)
 * 期望 Expect  : 0 every time (the total_picks <= 0 guard), no crash.
 * 断言 Assert  : three expect_eq calls, each against 0 */
static void ut_pick_04(void) {
  total_picks = 0;
  expect_eq("PICK-04", "wrap_pick(-3) empty", wrap_pick(-3), 0);
  expect_eq("PICK-04", "wrap_pick(0) empty", wrap_pick(0), 0);
  expect_eq("PICK-04", "wrap_pick(999) empty", wrap_pick(999), 0);
}

/* UT-C-PICK-05
 * 目的 Purpose : a corrupted negative pick count is treated as empty, not as
 *                a modulus.
 * 输入 Input   : total_picks = -4; wrap_pick(3)
 * 期望 Expect  : 0.
 * 断言 Assert  : expect_eq("PICK-05", "wrap_pick(3) at -4", ..., 0) */
static void ut_pick_05(void) {
  total_picks = -4;
  expect_eq("PICK-05", "wrap_pick(3) corrupt total", wrap_pick(3), 0);
}

/* --------------------------------------------------------- design counts */

/* UT-C-PICK-06
 * 目的 Purpose : the pick total is the sum of the block lengths, and an empty
 *                design reports zero rather than a stale value.
 * 输入 Input   : spec = {{1,2},{2,3},{4,2}} then spec_count = 0
 * 期望 Expect  : design_total_picks() == 7, then 0.
 * 断言 Assert  : expect_eq("PICK-06", ...) on both calls */
static void ut_pick_06(void) {
  host_set_spec(kSeven, 3);
  expect_eq("PICK-06", "total of 3 blocks", design_total_picks(), 7);
  spec_count = 0;
  expect_eq("PICK-06", "empty spec", design_total_picks(), 0);
}

/* ---------------------------------------------------------- decompress */

/* UT-C-PICK-07
 * 目的 Purpose : cumulative block offsets let the run loop and block jumps
 *                resolve each pick's box, position, and block length.
 * 输入 Input   : design_total_picks = 7 ({{1,2},{2,3},{4,2}}),
 *                decompress_pattern()
 * 期望 Expect  : returns true; total_picks == 7;
 *                pattern = 1,1,2,2,2,4,4 / pos = 1,2,1,2,3,1,2 /
 *                len = 2,2,3,3,3,2,2.
 * 断言 Assert  : expect_eq on the return and total_picks; expect_pick_info for
 *                each pick */
static void ut_pick_07(void) {
  const int want_box[7] = {1, 1, 2, 2, 2, 4, 4};
  const int want_pos[7] = {1, 2, 1, 2, 3, 1, 2};
  const int want_len[7] = {2, 2, 3, 3, 3, 2, 2};
  expect_eq("PICK-07", "decompress returns true", host_load_design(kSeven, 3), 1);
  expect_eq("PICK-07", "total_picks", total_picks, 7);
  for (int i = 0; i < 7; ++i) {
    expect_pick_info("PICK-07", i, want_box[i], want_pos[i], want_len[i]);
  }
}

/* UT-C-PICK-08
 * 目的 Purpose : a design with no blocks is rejected, and the run loop is not
 *                left with a half-built pattern.
 * 输入 Input   : spec_count = 0, decompress_pattern()
 * 期望 Expect  : returns false; total_picks == 0.
 * 断言 Assert  : expect_eq("PICK-08", ...) on the return and total_picks */
static void ut_pick_08(void) {
  expect_eq("PICK-08", "empty design rejected", host_load_design(NULL, 0), 0);
  expect_eq("PICK-08", "total_picks stays 0", total_picks, 0);
}

/* UT-C-PICK-09 checks that minimum and ordinary packed values expand without
 * an off-by-one: one BOX 1 pick followed by three BOX 2 picks. */
static void ut_pick_09(void) {
  static const PatternBlock kPackedValues[] = {{1, 1}, {2, 3}};
  expect_eq("PICK-09", "design accepted",
            host_load_design(kPackedValues, 2), 1);
  expect_eq("PICK-09", "total_picks", total_picks, 4);
  expect_pick_info("PICK-09", 0, 1, 1, 1);
  for (int i = 1; i < 4; ++i) {
    expect_pick_info("PICK-09", i, 2, i, 3);
  }
}

/* UT-C-PICK-10
 * 目的 Purpose : a design at MAX_PICKS_TOTAL is legal -- the boundary case
 *                for the total-pick limit.
 * 输入 Input   : blocks containing MAX_PICKS_TOTAL picks, each within the
 *                per-block limit.
 * 期望 Expect  : true; total_picks == MAX_PICKS_TOTAL and the final pick
 *                resolves to the correct block position and length.
 * 断言 Assert  : expect_eq on return and total; expect_pick_info at the end */
static void ut_pick_10(void) {
  static PatternBlock full[MAX_BLOCKS];
  const int count = make_blocks_for_total(full, MAX_PICKS_TOTAL);
  const int last_start = (count - 1) * MAX_PICKS_PER_BLOCK;
  const int last_len = MAX_PICKS_TOTAL - last_start;
  const int last_box = ((count - 1) % 2) + 1;
  expect_eq("PICK-10", "test design fits block limit", count > 0, 1);
  expect_eq("PICK-10", "exact-size design accepted",
            host_load_design(full, count), 1);
  expect_eq("PICK-10", "total_picks", total_picks, MAX_PICKS_TOTAL);
  expect_pick_info("PICK-10", MAX_PICKS_TOTAL - 1, last_box, last_len,
                   last_len);
}

/* UT-C-PICK-11
 * 目的 Purpose : one pick past the configured cap must be refused.
 * 输入 Input   : valid-sized blocks totaling MAX_PICKS_TOTAL + 1 picks
 * 期望 Expect  : false; total_picks == MAX_PICKS_TOTAL (truncated, not
 *                wrapped); the last in-range pick still resolves correctly.
 * 断言 Assert  : expect_eq on return and total_picks; expect_pick_info on the
 *                last in-range pick */
static void ut_pick_11(void) {
  static PatternBlock over[MAX_BLOCKS];
  const int count = make_blocks_for_total(over, MAX_PICKS_TOTAL + 1);
  const int last_valid_block = (MAX_PICKS_TOTAL - 1) / MAX_PICKS_PER_BLOCK;
  const int block_start = last_valid_block * MAX_PICKS_PER_BLOCK;
  const int block_len =
      MAX_PICKS_TOTAL + 1 - block_start > MAX_PICKS_PER_BLOCK
          ? MAX_PICKS_PER_BLOCK
          : MAX_PICKS_TOTAL + 1 - block_start;
  const int block_box = (last_valid_block % 2) + 1;
  expect_eq("PICK-11", "test design fits block limit", count > 0, 1);
  expect_eq("PICK-11", "oversized design rejected",
            host_load_design(over, count), 0);
  expect_eq("PICK-11", "total_picks capped", total_picks, MAX_PICKS_TOTAL);
  expect_pick_info("PICK-11", MAX_PICKS_TOTAL - 1, block_box,
                   MAX_PICKS_TOTAL - block_start, block_len);
}

/* --------------------------------------------------------------- jog */

/* UT-C-PICK-12
 * 目的 Purpose : jogging forward advances the pick, the woven count, the crank
 *                phase and the dirty flag, and refreshes the displays once.
 * 输入 Input   : 7-pick design at index 0, picks_woven 0, crank 999;
 *                jog_pick(1)
 * 期望 Expect  : index 1; picks_woven 1; crank 0; flag true; update_outputs
 *                called once with 1; run state marked dirty once.
 * 断言 Assert  : six expect_eq calls */
static void ut_pick_12(void) {
  host_load_design(kSeven, 3);
  current_pick_index = 0;
  picks_woven = 0;
  virtual_crank_angle = 999;
  pick_incremented_flag = false;
  jog_pick(1);
  expect_eq("PICK-12", "current_pick_index", current_pick_index, 1);
  expect_eq("PICK-12", "picks_woven", picks_woven, 1);
  expect_eq("PICK-12", "virtual_crank_angle reset", virtual_crank_angle, 0);
  expect_eq("PICK-12", "pick_incremented_flag", pick_incremented_flag, 1);
  expect_eq("PICK-12", "update_outputs calls", host_output_calls, 1);
  expect_eq("PICK-12", "update_outputs index", host_output_last_index, 1);
  expect_eq("PICK-12", "run state dirty calls", host_dirty_calls, 1);
}

/* UT-C-PICK-13
 * 目的 Purpose : stepping back from pick 1 wraps to the last pick, and the
 *                woven counter clamps at zero instead of going negative -- the
 *                value that is written to EEPROM on every save.
 * 输入 Input   : 7-pick design at index 0, picks_woven 0; jog_pick(-1)
 * 期望 Expect  : index 6 (BOX 4); picks_woven stays 0.
 * 断言 Assert  : expect_eq on index and picks_woven; expect_pick_info at index 6 */
static void ut_pick_13(void) {
  host_load_design(kSeven, 3);
  current_pick_index = 0;
  picks_woven = 0;
  jog_pick(-1);
  expect_eq("PICK-13", "current_pick_index", current_pick_index, 6);
  expect_eq("PICK-13", "picks_woven never negative", picks_woven, 0);
  expect_pick_info("PICK-13", current_pick_index, 4, 2, 2);
}

/* UT-C-PICK-14
 * 目的 Purpose : stepping forward from the last pick returns to pick 1 and
 *                still counts the pick.
 * 输入 Input   : 7-pick design at index 6, picks_woven 40; jog_pick(1)
 * 期望 Expect  : index 0; picks_woven 41.
 * 断言 Assert  : expect_eq on index and picks_woven */
static void ut_pick_14(void) {
  host_load_design(kSeven, 3);
  current_pick_index = 6;
  picks_woven = 40;
  jog_pick(1);
  expect_eq("PICK-14", "current_pick_index", current_pick_index, 0);
  expect_eq("PICK-14", "picks_woven", picks_woven, 41);
}

/* UT-C-PICK-15
 * 目的 Purpose : with nothing loaded, no navigator may move the index, dirty
 *                the run state or refresh the displays.
 * 输入 Input   : total_picks 0, stale current_pick_index 3; jog_pick(1),
 *                host_jump_block(1), host_jump_to_pick(2)
 * 期望 Expect  : index stays 3; zero display refreshes; zero dirty marks.
 * 断言 Assert  : expect_eq on index, host_output_calls, host_dirty_calls */
static void ut_pick_15(void) {
  total_picks = 0;
  current_pick_index = 3;
  jog_pick(1);
  host_jump_block(1);
  host_jump_to_pick(2);
  expect_eq("PICK-15", "index untouched", current_pick_index, 3);
  expect_eq("PICK-15", "no display refresh", host_output_calls, 0);
  expect_eq("PICK-15", "no dirty mark", host_dirty_calls, 0);
}

/* ------------------------------------------------------------ jump to */

/* UT-C-PICK-16
 * 目的 Purpose : a typed-in pick number is clamped to the pattern, and
 *                navigation never inflates the woven count -- going to pick 4
 *                is not weaving four picks.
 * 输入 Input   : 7-pick design, picks_woven 50; jump_to_pick(0), (99), (4)
 * 期望 Expect  : index 0, then 6, then 3; picks_woven still 50.
 * 断言 Assert  : four expect_eq calls */
static void ut_pick_16(void) {
  host_load_design(kSeven, 3);
  picks_woven = 50;
  host_jump_to_pick(0);
  expect_eq("PICK-16", "clamped below", current_pick_index, 0);
  host_jump_to_pick(99);
  expect_eq("PICK-16", "clamped above", current_pick_index, 6);
  host_jump_to_pick(4);
  expect_eq("PICK-16", "pick 4 -> index 3", current_pick_index, 3);
  expect_eq("PICK-16", "picks_woven unchanged", picks_woven, 50);
}

/* ---------------------------------------------------------- jump block */

/* UT-C-PICK-17
 * 目的 Purpose : NEXT BOX goes to the first pick of the following block, and
 *                from the final block wraps to the first pick of the design.
 * 输入 Input   : 7-pick design; index 1 (2nd pick of block 1) then index 5
 *                (1st pick of block 3); jump_block(+1) each time
 * 期望 Expect  : index 2 (BOX 2), then index 0 (BOX 1); crank reset, flag set,
 *                one display refresh per jump; picks_woven untouched.
 * 断言 Assert  : expect_eq on index, box, refresh count and picks_woven */
static void ut_pick_17(void) {
  host_load_design(kSeven, 3);
  picks_woven = 11;
  current_pick_index = 1;
  host_jump_block(1);
  expect_eq("PICK-17", "mid-block to next block start", current_pick_index, 2);
  expect_pick_info("PICK-17", current_pick_index, 2, 1, 3);
  expect_eq("PICK-17", "crank reset", virtual_crank_angle, 0);
  expect_eq("PICK-17", "increment flag set", pick_incremented_flag, 1);
  current_pick_index = 5;
  host_jump_block(1);
  expect_eq("PICK-17", "last block wraps to pick 1", current_pick_index, 0);
  expect_eq("PICK-17", "two refreshes", host_output_calls, 2);
  expect_eq("PICK-17", "picks_woven unchanged", picks_woven, 11);
}

/* UT-C-PICK-18
 * 目的 Purpose : PREV BOX lands on the first pick of the previous block, not
 *                its last pick, from a block start and from mid-block; from
 *                block 1 it wraps to the first pick of the last block.
 * 输入 Input   : 7-pick design; index 2, then 3 (block 2), then 0 (block 1);
 *                jump_block(-1) each time
 * 期望 Expect  : index 0, 0, then 5 (BOX 4); display refreshed with that index.
 * 断言 Assert  : expect_eq on index and box after each jump */
static void ut_pick_18(void) {
  host_load_design(kSeven, 3);
  current_pick_index = 2;
  host_jump_block(-1);
  expect_eq("PICK-18", "block start to prev block start", current_pick_index, 0);
  current_pick_index = 3;
  host_jump_block(-1);
  expect_eq("PICK-18", "mid block to prev block start", current_pick_index, 0);
  current_pick_index = 0;
  host_jump_block(-1);
  expect_eq("PICK-18", "block 1 wraps to block 3 start", current_pick_index, 5);
  expect_pick_info("PICK-18", current_pick_index, 4, 1, 2);
  expect_eq("PICK-18", "refresh index follows", host_output_last_index, 5);
}

/* UT-C-PICK-19 ensures a packed block above the per-block limit is rejected. */
static void ut_pick_19(void) {
  host_reset();
  design_spec[0].box_m1 = 0;
  design_spec[0].picks_m1 = 0x3FFF;
  spec_count = 1;
  expect_eq("PICK-19", "oversized packed design rejected",
            decompress_pattern(), 0);
  expect_eq("PICK-19", "no invalid picks exposed", total_picks, 0);
}

/* UT-C-PICK-20
 * 目的 Purpose : the full pick limit may span multiple valid-sized blocks.
 * 输入 Input   : blocks containing exactly MAX_PICKS_TOTAL picks.
 * 期望 Expect  : accepted; the last block and final pick resolve correctly.
 * 断言 Assert  : expect_eq on the return, total and boundary entries */
static void ut_pick_20(void) {
  static PatternBlock split[MAX_BLOCKS];
  const int count = make_blocks_for_total(split, MAX_PICKS_TOTAL);
  const int last_start = (count - 1) * MAX_PICKS_PER_BLOCK;
  const int last_len = MAX_PICKS_TOTAL - last_start;
  const int last_box = ((count - 1) % 2) + 1;
  expect_eq("PICK-20", "split exact-size design accepted",
            host_load_design(split, count), 1);
  expect_eq("PICK-20", "total_picks", total_picks, MAX_PICKS_TOTAL);
  expect_pick_info("PICK-20", last_start, last_box, 1, last_len);
  expect_pick_info("PICK-20", MAX_PICKS_TOTAL - 1, last_box, last_len,
                   last_len);
}

/* UT-C-PICK-21
 * 目的 Purpose : cumulative block lengths beyond the table limit are refused.
 * 输入 Input   : valid-sized blocks totaling MAX_PICKS_TOTAL + 1.
 * 期望 Expect  : returns false; total_picks is capped at MAX_PICKS_TOTAL.
 * 断言 Assert  : expect_eq on the return and total */
static void ut_pick_21(void) {
  static PatternBlock over[MAX_BLOCKS];
  const int count = make_blocks_for_total(over, MAX_PICKS_TOTAL + 1);
  expect_eq("PICK-21", "split oversized design rejected",
            host_load_design(over, count), 0);
  expect_eq("PICK-21", "total_picks capped", total_picks, MAX_PICKS_TOTAL);
}

/* ------------------------------------------------------------------ run */
//The Anonymous struct
static const struct {
  const char *id;
  const char *title;
  void (*fn)(void);
} kCases[] = {
    {"PICK-01", "wrap_pick: step back from pick 1", ut_pick_01},
    {"PICK-02", "wrap_pick: forward wrap and exact cycles", ut_pick_02},
    {"PICK-03", "wrap_pick: INT_MIN stays in range", ut_pick_03},
    {"PICK-04", "wrap_pick: empty design, no divide by zero", ut_pick_04},
    {"PICK-05", "wrap_pick: corrupted negative total", ut_pick_05},
    {"PICK-06", "design_total_picks: sum and empty", ut_pick_06},
    {"PICK-07", "decompress_pattern: tables for a 7-pick design", ut_pick_07},
    {"PICK-08", "decompress_pattern: empty design rejected", ut_pick_08},
    {"PICK-09", "decompress_pattern: packed block values decode", ut_pick_09},
    {"PICK-10", "decompress_pattern: exactly MAX_PICKS_TOTAL", ut_pick_10},
    {"PICK-11", "decompress_pattern: MAX_PICKS_TOTAL + 1 refused", ut_pick_11},
    {"PICK-12", "jog_pick(+1): full state update", ut_pick_12},
    {"PICK-13", "jog_pick(-1): wrap and counter clamp", ut_pick_13},
    {"PICK-14", "jog_pick(+1): wrap from the last pick", ut_pick_14},
    {"PICK-15", "navigators refuse an empty design", ut_pick_15},
    {"PICK-16", "jump_to_pick: clamps, no pick counted", ut_pick_16},
    {"PICK-17", "jump_block(+1): next block start and wrap", ut_pick_17},
    {"PICK-18", "jump_block(-1): previous block start and wrap", ut_pick_18},
    {"PICK-19", "decompress_pattern: oversized packed block rejected", ut_pick_19},
    {"PICK-20", "decompress_pattern: exact limit across blocks", ut_pick_20},
    {"PICK-21", "decompress_pattern: cumulative limit exceeded", ut_pick_21},
};

/* NOT-TESTED-ON-PC -- the rest of dropbox.ino needs the board. These belong in
 * an ordered on-device case sheet, not here:
 *   setup() / loop()             power-up, resume-from-EEPROM, crank timing
 *   apply_wanted_box()           coil pulse on the HIGH->LOW edge only
 *   update_outputs()             BCD + LCD refresh, I2C
 *   design_service_pending()     cross-core design swap under the mutex
 *   panel_command_post/service() web key queue, full queue, 1 s expiry
 *   run_menu() / program_design() keypad entry, ESC and idle auto-save
 *   ui_error(), design_print_serial(), Serial banner text
 */

int main(void) {
  int failed_cases = 0;
  printf("dropbox.ino pick-math unit tests " "(MAX_BLOCKS=%d, MAX_PICKS_TOTAL=%d)\n", MAX_BLOCKS, MAX_PICKS_TOTAL);
  for (unsigned i = 0; i < sizeof(kCases) / sizeof(kCases[0]); ++i) {
    const int before = g_failures;
    host_reset();
    kCases[i].fn();
    if (g_failures != before) {
      ++failed_cases;
      printf("FAIL %s  %s\n", kCases[i].id, kCases[i].title);
    } else {
      printf("PASS %s  %s\n", kCases[i].id, kCases[i].title);
    }
  }
  printf("\n%d cases, %d checks, %d failures -> %s\n",
         (int)(sizeof(kCases) / sizeof(kCases[0])), g_checks, g_failures,
         g_failures ? "EXIT 1" : "EXIT 0");
  return g_failures ? 1 : 0;
}
