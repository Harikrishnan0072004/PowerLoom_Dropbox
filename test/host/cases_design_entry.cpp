/* Host unit cases for keypad design entry, auto-save, and idle timeout cancel
 * in src/app/design_entry.cpp. Uses a fake millis()/delay() clock and scripted
 * keypad events so 2-minute timeouts run in milliseconds on PC. */
#include <Arduino.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dropbox_state.h"
#include "features/coils/coil_handling.h"
#include "features/diagnostics/log_buffer.h"
#include "features/display/bcd_display.h"
#include "features/display/lcd_driver.h"
#include "features/storage/storage_api.h"

HardwareSerial Serial;

static uint32_t g_now_ms = 0;
static int g_checks = 0;
static int g_failures = 0;

struct KeyEvent {
	uint32_t wait_ms;
	char key;
};

static const KeyEvent *g_events = NULL;
static size_t g_event_count = 0;
static size_t g_event_index = 0;
static uint32_t g_last_event_ms = 0;
static bool g_watchdog_tripped = false;

static int g_save_calls = 0;
static int g_loaded_calls = 0;
static int g_loaded_blocks = 0;
static int g_loaded_picks = 0;
static int g_cancel_calls = 0;
static int g_cancel_timed_out = -1;
static int g_error_calls = 0;

extern "C" {

PackedBlock design_spec[MAX_BLOCKS];
int spec_count = 0;
uint32_t shuttle_block_start[MAX_BLOCKS + 1];
int total_picks = 0;
int current_pick_index = 0;
long picks_woven = 0;

void log_buffer_write_n(const char *, size_t) {}

int design_total_picks(void)
{
	int sum = 0;
	for (int i = 0; i < spec_count; i++)
		sum += packed_block_picks(&design_spec[i]);
	return sum;
}

bool decompress_pattern(void)
{
	total_picks = design_total_picks();
	return total_picks > 0;
}

void design_print_serial(void) {}

void ui_error(const char *)
{
	++g_error_calls;
}

bool design_save_flash(void)
{
	++g_save_calls;
	return true;
}

int coil_release_active(void)
{
	return 0;
}

void display_box_number(int) {}

void lcd_cursor_hide(void) {}

void lcd_show_design_rows(const LcdDesignRow *, const LcdDesignRow *, uint8_t,
			  bool, uint8_t)
{
}

void lcd_show_design_loaded(int blocks, int picks)
{
	++g_loaded_calls;
	g_loaded_blocks = blocks;
	g_loaded_picks = picks;
}

void lcd_show_design_cancelled(bool timed_out)
{
	++g_cancel_calls;
	g_cancel_timed_out = timed_out ? 1 : 0;
}

void lcd_show_design_page(const PackedBlock *, int, const PackedBlock *, int) {}

char keypad_get_key(void)
{
	if (g_now_ms > 1000000UL) {
		g_watchdog_tripped = true;
		return '*';
	}
	if (g_event_index < g_event_count) {
		const KeyEvent &ev = g_events[g_event_index];
		if ((uint32_t)(g_now_ms - g_last_event_ms) >= ev.wait_ms) {
			g_last_event_ms = g_now_ms;
			++g_event_index;
			return ev.key;
		}
	}
	return 0;
}

} /* extern "C" */

uint32_t millis(void)
{
	return g_now_ms;
}

void delay(uint32_t ms)
{
	g_now_ms += ms;
}

static void expect_eq(const char *id, const char *what, long got, long want)
{
	++g_checks;
	if (got != want) {
		++g_failures;
		printf("  FAIL %s: %s -- expected %ld, got %ld\n", id, what,
		       want, got);
	}
}

static void reset_case(const KeyEvent *events, size_t count)
{
	g_now_ms = 0;
	g_events = events;
	g_event_count = count;
	g_event_index = 0;
	g_last_event_ms = 0;
	g_watchdog_tripped = false;
	g_save_calls = 0;
	g_loaded_calls = 0;
	g_loaded_blocks = 0;
	g_loaded_picks = 0;
	g_cancel_calls = 0;
	g_cancel_timed_out = -1;
	g_error_calls = 0;

	memset(design_spec, 0, sizeof(design_spec));
	packed_block_set_box(&design_spec[0], 3);
	packed_block_set_picks(&design_spec[0], 42);
	spec_count = 1;
	total_picks = 42;
}

/* Nothing typed in New design -> 2-min idle cancels & restores previous. */
static void ut_entry_01_empty_timeout_cancel(void)
{
	reset_case(NULL, 0);
	const bool ok = program_design(-1);
	expect_eq("ENTRY-01", "watchdog", g_watchdog_tripped, 0);
	expect_eq("ENTRY-01", "returns false", ok, 0);
	expect_eq("ENTRY-01", "save calls", g_save_calls, 0);
	expect_eq("ENTRY-01", "cancel calls", g_cancel_calls, 1);
	expect_eq("ENTRY-01", "timed_out flag", g_cancel_timed_out, 1);
	expect_eq("ENTRY-01", "restored count", spec_count, 1);
	expect_eq("ENTRY-01", "restored box", packed_block_box(&design_spec[0]),
		  3);
	expect_eq("ENTRY-01", "restored picks",
		  packed_block_picks(&design_spec[0]), 42);
}

/* Manual '*' cancel in New design -> shows non-timeout cancel & restores. */
static void ut_entry_02_manual_cancel(void)
{
	static const KeyEvent seq[] = {{10, '*'}};
	reset_case(seq, sizeof(seq) / sizeof(seq[0]));
	const bool ok = program_design(-1);
	expect_eq("ENTRY-02", "watchdog", g_watchdog_tripped, 0);
	expect_eq("ENTRY-02", "returns false", ok, 0);
	expect_eq("ENTRY-02", "save calls", g_save_calls, 0);
	expect_eq("ENTRY-02", "cancel calls", g_cancel_calls, 1);
	expect_eq("ENTRY-02", "timed_out flag", g_cancel_timed_out, 0);
	expect_eq("ENTRY-02", "restored count", spec_count, 1);
}

/* Box only ('1', 0 picks) -> stays open past 150 s, saves once picks arrive. */
static void ut_entry_03_box_only_stays_open(void)
{
	static const KeyEvent seq[] = {
	    {10, '1'},
	    {150000UL, '5'},
	};
	reset_case(seq, sizeof(seq) / sizeof(seq[0]));
	const bool ok = program_design(-1);
	expect_eq("ENTRY-03", "watchdog", g_watchdog_tripped, 0);
	expect_eq("ENTRY-03", "returns true", ok, 1);
	expect_eq("ENTRY-03", "elapsed >= 270s", g_now_ms >= 270000UL, 1);
	expect_eq("ENTRY-03", "save calls", g_save_calls, 1);
	expect_eq("ENTRY-03", "cancel calls", g_cancel_calls, 0);
	expect_eq("ENTRY-03", "spec_count", spec_count, 1);
	expect_eq("ENTRY-03", "box", packed_block_box(&design_spec[0]), 1);
	expect_eq("ENTRY-03", "picks", packed_block_picks(&design_spec[0]), 5);
}

/* Block 1 completed + Block 2 box-only -> stays open past 150 s, then saves
 * both blocks once Block 2 gets picks. */
static void ut_entry_04_second_block_box_only_stays_open(void)
{
	static const KeyEvent seq[] = {
	    {10, '1'},
	    {10, '5'},
	    {10, '#'},
	    {10, '2'},
	    {150000UL, '8'},
	};
	reset_case(seq, sizeof(seq) / sizeof(seq[0]));
	const bool ok = program_design(-1);
	expect_eq("ENTRY-04", "watchdog", g_watchdog_tripped, 0);
	expect_eq("ENTRY-04", "returns true", ok, 1);
	expect_eq("ENTRY-04", "elapsed >= 270s", g_now_ms >= 270000UL, 1);
	expect_eq("ENTRY-04", "save calls", g_save_calls, 1);
	expect_eq("ENTRY-04", "spec_count", spec_count, 2);
	expect_eq("ENTRY-04", "blk1 box", packed_block_box(&design_spec[0]), 1);
	expect_eq("ENTRY-04", "blk1 picks", packed_block_picks(&design_spec[0]),
		  5);
	expect_eq("ENTRY-04", "blk2 box", packed_block_box(&design_spec[1]), 2);
	expect_eq("ENTRY-04", "blk2 picks", packed_block_picks(&design_spec[1]),
		  8);
}

/* Block 1 completed + fresh blank Block 2 -> auto-saves Block 1 after 2 min. */
static void ut_entry_05_completed_block_autosaves(void)
{
	static const KeyEvent seq[] = {
	    {10, '2'},
	    {10, '1'},
	    {10, '2'},
	    {10, '#'},
	};
	reset_case(seq, sizeof(seq) / sizeof(seq[0]));
	const bool ok = program_design(-1);
	expect_eq("ENTRY-05", "watchdog", g_watchdog_tripped, 0);
	expect_eq("ENTRY-05", "returns true", ok, 1);
	expect_eq("ENTRY-05", "save calls", g_save_calls, 1);
	expect_eq("ENTRY-05", "loaded blocks", g_loaded_blocks, 1);
	expect_eq("ENTRY-05", "loaded picks", g_loaded_picks, 12);
	expect_eq("ENTRY-05", "spec_count", spec_count, 1);
	expect_eq("ENTRY-05", "box", packed_block_box(&design_spec[0]), 2);
	expect_eq("ENTRY-05", "picks", packed_block_picks(&design_spec[0]), 12);
}

/* New design: 'R' on empty BOX stays on BOX; once box 1-4 is chosen, L/R works. */
static void ut_entry_06_new_design_requires_box_key(void)
{
	static const KeyEvent seq[] = {
	    {10, 'R'}, /* empty BOX_ -> must stay on BOX */
	    {10, '0'}, /* rejected: BOX must be 1-4 */
	    {10, '5'}, /* rejected: BOX must be 1-4 */
	    {10, '1'}, /* valid box -> moves to picks */
	    {10, 'L'}, /* back to BOX1 (new_box == 1) */
	    {10, 'R'}, /* box already set -> moves to picks */
	    {10, '7'},
	    {10, '#'},
	    {10, '#'},
	};
	reset_case(seq, sizeof(seq) / sizeof(seq[0]));
	const bool ok = program_design(-1);
	expect_eq("ENTRY-06", "watchdog", g_watchdog_tripped, 0);
	expect_eq("ENTRY-06", "returns true", ok, 1);
	expect_eq("ENTRY-06", "error calls", g_error_calls, 2);
	expect_eq("ENTRY-06", "spec_count", spec_count, 1);
	expect_eq("ENTRY-06", "box", packed_block_box(&design_spec[0]), 1);
	expect_eq("ENTRY-06", "picks", packed_block_picks(&design_spec[0]), 7);
}

/* Edit mode: box & picks already exist, so R, L, and '#' move freely. */
static void ut_entry_07_edit_mode_requires_box_key(void)
{
	static const KeyEvent seq[] = {
	    {10, 'R'}, /* BOX3 -> moves to picks[0] */
	    {10, 'L'}, /* picks[0] -> back to BOX3 */
	    {10, '#'}, /* BOX3 -> moves to picks[0] */
	    {10, '6'},
	    {10, '5'},
	    {10, '#'}, /* updates blk 1 to {3, 65}, moves to working line */
	    {10, '#'}, /* finishes */
	};
	reset_case(seq, sizeof(seq) / sizeof(seq[0]));
	const bool ok = program_design(0);
	expect_eq("ENTRY-07", "watchdog", g_watchdog_tripped, 0);
	expect_eq("ENTRY-07", "returns true", ok, 1);
	expect_eq("ENTRY-07", "error calls", g_error_calls, 0);
	expect_eq("ENTRY-07", "spec_count", spec_count, 1);
	expect_eq("ENTRY-07", "box", packed_block_box(&design_spec[0]), 3);
	expect_eq("ENTRY-07", "picks", packed_block_picks(&design_spec[0]), 65);
}

/* Picks: leading '0' at cursor 0 is rejected, while '0' after digit works. */
static void ut_entry_08_picks_disallow_leading_zero(void)
{
	static const KeyEvent seq[] = {
	    {10, '1'},
	    {10, '0'}, /* rejected at cursor 0 */
	    {10, '2'}, /* cursor 0 -> '2', moves to cursor 1 */
	    {10, '0'}, /* allowed at cursor 1 -> "20" */
	    {10, '#'},
	    {10, '#'},
	};
	reset_case(seq, sizeof(seq) / sizeof(seq[0]));
	const bool ok = program_design(-1);
	expect_eq("ENTRY-08", "watchdog", g_watchdog_tripped, 0);
	expect_eq("ENTRY-08", "returns true", ok, 1);
	expect_eq("ENTRY-08", "error calls", g_error_calls, 1);
	expect_eq("ENTRY-08", "spec_count", spec_count, 1);
	expect_eq("ENTRY-08", "box", packed_block_box(&design_spec[0]), 1);
	expect_eq("ENTRY-08", "picks", packed_block_picks(&design_spec[0]), 20);
}

/* New design: box entered with 0 picks -> '#' on BOX must NOT save/exit. */
static void ut_entry_09_box_without_picks_blocks_hash_exit(void)
{
	static const KeyEvent seq[] = {
	    {10, '1'},
	    {10, '5'},
	    {10, '#'}, /* blk 1 saved */
	    {10, '2'}, /* blk 2 box only, picks == 0 */
	    {10, 'L'}, /* back onto BOX2 */
	    {10, '#'}, /* must reject ("Picks must be > 0"), not save/exit */
	    {10, '9'}, /* enter picks for blk 2 */
	    {10, '#'}, /* save blk 2 */
	    {10, '#'}, /* finish */
	};
	reset_case(seq, sizeof(seq) / sizeof(seq[0]));
	const bool ok = program_design(-1);
	expect_eq("ENTRY-09", "watchdog", g_watchdog_tripped, 0);
	expect_eq("ENTRY-09", "returns true", ok, 1);
	expect_eq("ENTRY-09", "error calls", g_error_calls, 1);
	expect_eq("ENTRY-09", "save calls", g_save_calls, 1);
	expect_eq("ENTRY-09", "spec_count", spec_count, 2);
	expect_eq("ENTRY-09", "blk2 box", packed_block_box(&design_spec[1]), 2);
	expect_eq("ENTRY-09", "blk2 picks", packed_block_picks(&design_spec[1]),
		  9);
}

/* Edit mode: cleared picks (0) -> stays open past 2 min and rejects '#'. */
static void ut_entry_10_edit_zero_picks_stays_and_blocks_save(void)
{
	static const KeyEvent seq[] = {
	    {10, 'R'},       /* into picks ("42") */
	    {10, '*'},       /* delete '4' -> "2" */
	    {10, '*'},       /* delete '2' -> "" (picks == 0) */
	    {150000UL, '#'}, /* stayed past 2 min; '#' rejects picks == 0 */
	    {10, '8'},       /* enter valid pick */
	    {10, '#'},       /* update blk 1 */
	    {10, '#'},       /* finish */
	};
	reset_case(seq, sizeof(seq) / sizeof(seq[0]));
	const bool ok = program_design(0);
	expect_eq("ENTRY-10", "watchdog", g_watchdog_tripped, 0);
	expect_eq("ENTRY-10", "returns true", ok, 1);
	expect_eq("ENTRY-10", "elapsed >= 150s", g_now_ms >= 150000UL, 1);
	expect_eq("ENTRY-10", "error calls", g_error_calls, 1);
	expect_eq("ENTRY-10", "save calls", g_save_calls, 1);
	expect_eq("ENTRY-10", "spec_count", spec_count, 1);
	expect_eq("ENTRY-10", "box", packed_block_box(&design_spec[0]), 3);
	expect_eq("ENTRY-10", "picks", packed_block_picks(&design_spec[0]), 8);
}

/* '*' on a non-empty working BOX erases that box instead of cancelling. */
static void ut_entry_11_star_erases_working_box(void)
{
	static const KeyEvent seq[] = {
	    {10, '1'}, {10, '9'}, {10, '2'}, {10, '9'}, {10, '2'}, {10, '#'},
	    {10, '2'}, /* wrong box on S2 -> moves to picks */
	    {10, '*'}, /* picks empty -> back to BOX2 */
	    {10, '*'}, /* BOX2 != 0 -> erases to BOX_, stays in New mode */
	    {10, '3'}, /* choose correct box 3 */
	    {10, '4'},
	    {10, '#'}, /* store S2 */
	    {10, '#'}, /* finish */
	};
	reset_case(seq, sizeof(seq) / sizeof(seq[0]));
	const bool ok = program_design(-1);
	expect_eq("ENTRY-11", "watchdog", g_watchdog_tripped, 0);
	expect_eq("ENTRY-11", "returns true", ok, 1);
	expect_eq("ENTRY-11", "cancel calls", g_cancel_calls, 0);
	expect_eq("ENTRY-11", "save calls", g_save_calls, 1);
	expect_eq("ENTRY-11", "spec_count", spec_count, 2);
	expect_eq("ENTRY-11", "blk1 box", packed_block_box(&design_spec[0]), 1);
	expect_eq("ENTRY-11", "blk1 picks", packed_block_picks(&design_spec[0]),
		  9292);
	expect_eq("ENTRY-11", "blk2 box", packed_block_box(&design_spec[1]), 3);
	expect_eq("ENTRY-11", "blk2 picks", packed_block_picks(&design_spec[1]),
		  4);
}

/* '*' once BOX_ is empty cancels the design and restores previous_spec. */
static void ut_entry_12_star_on_empty_box_cancels(void)
{
	static const KeyEvent seq[] = {
	    {10, '1'}, {10, '9'}, {10, '2'}, {10, '9'}, {10, '2'}, {10, '#'},
	    {10, '2'}, /* wrong box on S2 */
	    {10, '*'}, /* back to BOX2 */
	    {10, '*'}, /* erase BOX2 -> BOX_ */
	    {10, '*'}, /* BOX_ is empty -> cancels whole design */
	};
	reset_case(seq, sizeof(seq) / sizeof(seq[0]));
	const bool ok = program_design(-1);
	expect_eq("ENTRY-12", "watchdog", g_watchdog_tripped, 0);
	expect_eq("ENTRY-12", "returns false", ok, 0);
	expect_eq("ENTRY-12", "cancel calls", g_cancel_calls, 1);
	expect_eq("ENTRY-12", "save calls", g_save_calls, 0);
	expect_eq("ENTRY-12", "restored count", spec_count, 1);
	expect_eq("ENTRY-12", "restored box", packed_block_box(&design_spec[0]),
		  3);
	expect_eq("ENTRY-12", "restored picks",
		  packed_block_picks(&design_spec[0]), 42);
}

int main(void)
{
	struct {
		const char *id;
		const char *title;
		void (*fn)(void);
	} cases[] = {
	    {"ENTRY-01", "empty new design: 2-min timeout cancels",
	     ut_entry_01_empty_timeout_cancel},
	    {"ENTRY-02", "new design: manual '*' cancel",
	     ut_entry_02_manual_cancel},
	    {"ENTRY-03", "new design: box-only stays open past 2 min",
	     ut_entry_03_box_only_stays_open},
	    {"ENTRY-04", "block 2 box-only stays open past 2 min",
	     ut_entry_04_second_block_box_only_stays_open},
	    {"ENTRY-05", "completed block: 2-min idle auto-saves",
	     ut_entry_05_completed_block_autosaves},
	    {"ENTRY-06", "new design: R on empty BOX stays on BOX",
	     ut_entry_06_new_design_requires_box_key},
	    {"ENTRY-07", "edit mode: R, L, and # work on existing BOX",
	     ut_entry_07_edit_mode_requires_box_key},
	    {"ENTRY-08", "picks: disallow leading zero at cursor 0",
	     ut_entry_08_picks_disallow_leading_zero},
	    {"ENTRY-09", "new design: box with 0 picks blocks '#' exit",
	     ut_entry_09_box_without_picks_blocks_hash_exit},
	    {"ENTRY-10", "edit mode: 0 picks stays past 2 min and blocks '#'",
	     ut_entry_10_edit_zero_picks_stays_and_blocks_save},
	    {"ENTRY-11", "new design: '*' on filled BOX erases box only",
	     ut_entry_11_star_erases_working_box},
	    {"ENTRY-12", "new design: '*' on empty BOX_ cancels",
	     ut_entry_12_star_on_empty_box_cancels},
	};

	int failed_cases = 0;
	printf("design_entry.cpp unit tests\n");
	for (unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
		const int before = g_failures;
		cases[i].fn();
		if (g_failures != before) {
			++failed_cases;
			printf("FAIL %s  %s\n", cases[i].id, cases[i].title);
		} else {
			printf("PASS %s  %s\n", cases[i].id, cases[i].title);
		}
	}
	printf("\n%d cases, %d checks, %d failures -> %s\n",
	       (int)(sizeof(cases) / sizeof(cases[0])), g_checks, g_failures,
	       g_failures ? "EXIT 1" : "EXIT 0");
	return g_failures ? 1 : 0;
}
