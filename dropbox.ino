
/* TilT Drop Box shared application. Board-specific setup is selected by
 * board_config.h for RP2040, ESP32-WROOM, or ESP32-S3-WROOM-1. */

#include <Arduino.h>
#if defined(ARDUINO_ARCH_ESP32)
#include <esp_ota_ops.h>
#include <esp_system.h>
#endif

#include "include/dropbox_state.h"
#include "include/features/storage/storage_api.h"
#include "include/features/storage/service_settings.h"
#include "include/features/service/service_mode.h"
#include "include/features/service/design_source.h"
#include "include/features/display/lcd_driver.h"
#include "include/features/display/bcd_display.h"
#include "include/features/indicators/heartbeat.h"
#include "include/features/coils/coil_handling.h"
#include "include/features/sensors/sensor_handling.h"
#include "include/features/sensors/warp_sense.h"
#include "include/features/sensors/weft_sense.h"
#include "include/features/connectivity/ota.h"
#include "include/features/connectivity/wifi_portal.h"
#include "include/features/diagnostics/log_buffer.h"
#include "include/features/diagnostics/log_flash.h"
#include "include/firmware_version.h"
#include "include/platform_api.h"
#include "include/features/diagnostics/log_serial.h"

/* Every sketch Serial print goes to USB and to the web /logs ring. */
#define Serial logSerial

/* TEST ONLY: bring the OTA portal up on every boot. Set to 0 for production. */
#define DROPBOX_OTA_PORTAL_ON_BOOT 1

/* ESP32 FreeRTOS exposes the calling core; single-core parts are always 0. */
#if defined(ARDUINO_ARCH_ESP32)
#define DROPBOX_CORE_ID() xPortGetCoreID()
#else
#define DROPBOX_CORE_ID() 0
#endif

const char keymap[KP_ROWS][KP_COLS] = {{'1', '2', '3', '4'},
				       {'5', '6', '7', '8'},
				       {'9', '0', '*', 'L'},
				       {'B', 'R', '#', 'A'}};
const PatternBlock default_spec[] = {{1, 80}, {2, 4},  {1, 4}, {2, 2}, {3, 30},
				     {2, 2},  {4, 10}, {1, 2}, {2, 2}, {3, 30},
				     {2, 2},  {1, 4},  {2, 4}, {4, 20}};
const int default_spec_count = sizeof(default_spec) / sizeof(default_spec[0]);

PatternBlock design_spec[MAX_BLOCKS];
int spec_count = 0;

uint8_t shuttle_pattern[MAX_PICKS_TOTAL];
uint16_t shuttle_set_pos[MAX_PICKS_TOTAL];
uint16_t shuttle_set_len[MAX_PICKS_TOTAL];
int total_picks = 0;

int current_pick_index = 0;
long picks_woven = 0;

bool last_switch_state = true;
int virtual_crank_angle = 0;
bool pick_incremented_flag = false;

uint32_t ms_per_degree = 3;
uint32_t last_degree_ms = 0;

MachineState machine_state = ST_RUN;

/** Return the human-readable name for a box number. */
const char *box_label(int box)
{
	switch (box) {
	case 1:
		return "Base Level";
	case 2:
		return "Lift +1";
	case 3:
		return "Lift +2";
	case 4:
		return "Full Lift";
	default:
		return "";
	}
}

/** Initialize keypad rows as high-impedance and columns as pulled-up inputs. */
void keypad_init()
{
#if DROPBOX_FEATURE_KEYPAD
	for (int r = 0; r < KP_ROWS; r++) {
		pinMode(kp_row_pins[r], OUTPUT);
		digitalWrite(kp_row_pins[r], LOW);
		pinMode(kp_row_pins[r], INPUT);
	}
	for (int c = 0; c < KP_COLS; c++)
		pinMode(kp_col_pins[c], INPUT_PULLUP);
#endif
}

/** Scan the keypad matrix once and return the first currently pressed key. */
char keypad_scan_raw()
{
#if DROPBOX_FEATURE_KEYPAD
	if (ota_upload_active())
		return 0;
	for (int r = 0; r < KP_ROWS; r++) {
		pinMode(kp_row_pins[r], OUTPUT);
		delayMicroseconds(5);
		for (int c = 0; c < KP_COLS; c++) {
			if (digitalRead(kp_col_pins[c]) == LOW) {
				pinMode(kp_row_pins[r], INPUT);
				return keymap[r][c];
			}
		}
		pinMode(kp_row_pins[r], INPUT);
	}
#endif
	return 0;
}

/** Debounce keypad input and optionally emit repeat events for held keys. */
char keypad_read(bool allow_repeat)
{
#if DROPBOX_FEATURE_KEYPAD
	static char stable = 0;
	static char candidate = 0;
	static uint32_t settle_at = 0;
	static uint32_t next_repeat = 0;

	/* Driving the matrix while the flash log erases or writes internal
	 * flash resets the chip, so skip this poll instead of scanning. The
	 * debounce state is untouched, so the press is seen on the next pass. */
	if (!flash_log_scan_lock())
		return 0;

	char now = keypad_scan_raw();
	flash_log_scan_unlock();

	uint32_t t = millis();

	if (now != candidate) {
		candidate = now;
		settle_at = t + KEY_DEBOUNCE_MS;
		return 0;
	}
	// Signed subtraction keeps the debounce deadline safe across millis()
	// rollover.
	if ((int32_t)(t - settle_at) < 0)
		return 0;

	if (candidate != stable) {
		stable = candidate;
		if (stable != 0) {
			next_repeat = t + KEY_REPEAT_DELAY_MS;
			Serial.printf("[KEY] '%c' pressed  (state=%d)\n",
				      stable, machine_state);
			return stable;
		}
		return 0;
	}

	if (allow_repeat && stable != 0 && (int32_t)(t - next_repeat) >= 0) {
		next_repeat = t + KEY_REPEAT_RATE_MS;
		Serial.printf("[KEY] '%c' repeat   (state=%d)\n", stable,
			      machine_state);
		return stable;
	}
	return 0;
#else
	(void)allow_repeat;
	return 0;
#endif
}

/** Read one debounced key event without auto-repeat. */
char keypad_get_key()
{
	return keypad_read(false);
}
/** Read one debounced key event with auto-repeat enabled. */
char keypad_get_key_repeat()
{
	return keypad_read(true);
}

/** Block until a non-repeating debounced key press is received. */
char keypad_wait_key()
{
	char k;
	while ((k = keypad_get_key()) == 0) {
		delay(1);
	}
	return k;
}

/** Copy the built-in pattern into the active design. */
void design_load_default()
{
	spec_count = 0;
	for (int i = 0; i < default_spec_count && i < MAX_BLOCKS; i++)
		design_spec[spec_count++] = default_spec[i];
}

/** Return the total number of picks represented by the active design. */
int design_total_picks()
{
	int sum = 0;
	for (int i = 0; i < spec_count; i++)
		sum += design_spec[i].picks;
	return sum;
}

/** Expand design blocks into per-pick arrays used by the run loop. */
bool decompress_pattern()
{
	int index = 0;
	for (int i = 0; i < spec_count; i++) {
		for (int p = 0; p < design_spec[i].picks; p++) {
			if (index >= MAX_PICKS_TOTAL) {
				total_picks = index;
				return false;
			}
			shuttle_pattern[index] = design_spec[i].box;
			shuttle_set_pos[index] = p + 1;
			shuttle_set_len[index] = design_spec[i].picks;
			index++;
		}
	}
	total_picks = index;
	return total_picks > 0;
}

/** Wrap an arbitrary pick index into the active pattern's valid range. */
int wrap_pick(int i)
{
	if (total_picks <= 0)
		return 0;
	int r = i % total_picks;
	if (r < 0)
		r += total_picks;
	return r;
}

/** Print the active compressed design to the serial console. */
void design_print_serial()
{
	Serial.printf("\n--- DESIGN (%d blocks, %d picks) ---\n", spec_count,
		      design_total_picks());
	for (int i = 0; i < spec_count; i++)
		Serial.printf("  Blk %2d : BOX %d x %3d picks  (%s)\n", i + 1,
			      design_spec[i].box, design_spec[i].picks,
			      box_label(design_spec[i].box));
	Serial.println("-----------------------------------");
}

/** Display and log an operator input error for a short interval. */
void ui_error(const char *msg)
{
	lcd_show_error(msg);
	Serial.printf("[INPUT REJECTED] %s\n", msg);
	delay(900);
}

/* --- Web design updates -------------------------------------------------
 * The portal task runs on core 0 and must never touch design_spec or the
 * shuttle arrays: the machine loop rewrites them when it applies a queued
 * design. One pending slot, applied between loop() iterations. */

#define DESIGN_IDLE_MS 2000

#if defined(ARDUINO_ARCH_ESP32)
static portMUX_TYPE designMux = portMUX_INITIALIZER_UNLOCKED;
#define DESIGN_LOCK()   do { portENTER_CRITICAL(&designMux); } while (0)
#define DESIGN_UNLOCK() do { portEXIT_CRITICAL(&designMux); } while (0)
#else
#define DESIGN_LOCK()   do { } while (0)
#define DESIGN_UNLOCK() do { } while (0)
#endif

static PatternBlock designPendingBlocks[MAX_BLOCKS];
static volatile int designPendingCount = 0;
static volatile bool designPending = false;
static volatile bool designPendingIsSource = false;
static volatile uint8_t designPendingSource = 0;
static volatile int designLastSeenPick = -1;
static volatile uint32_t designLastPickChangeMs = 0;
static volatile DesignUpdateState designLastState = DESIGN_UPDATE_NONE;
static volatile uint32_t designLastStateMs = 0;

static void design_track_idle()
{
	const int idx = current_pick_index;
	if (idx != designLastSeenPick) {
		designLastSeenPick = idx;
		designLastPickChangeMs = millis();
	}
}

static bool design_machine_idle()
{
	return machine_state != ST_JAM &&
	       (uint32_t)(millis() - designLastPickChangeMs) >= DESIGN_IDLE_MS;
}

bool loom_running_live(void)
{
	return machine_state == ST_RUN && !design_machine_idle();
}

bool loom_idle(void)
{
	return design_machine_idle();
}

static uint32_t designNoticeUntilMs = 0;
#if DROPBOX_FEATURE_WARP_SENSE || DROPBOX_FEATURE_WEFT_SENSE
static uint32_t sensorNoticeUntilMs = 0;
#endif

static void design_show_notice(bool saved)
{
	lcd_show_notice(saved);
	designNoticeUntilMs = millis() + 2000;
}

DesignRequestResult design_request_update(const PatternBlock *blocks, int count)
{
	if (!blocks || count < 1 || count > MAX_BLOCKS)
		return DESIGN_REQUEST_INVALID;

	int total = 0;
	for (int i = 0; i < count; i++) {
		if (blocks[i].box < 1 || blocks[i].box > 4 ||
		    blocks[i].picks < 1 ||
		    blocks[i].picks > MAX_PICKS_PER_BLOCK)
			return DESIGN_REQUEST_INVALID;
		total += blocks[i].picks;
		if (total > MAX_PICKS_TOTAL)
			return DESIGN_REQUEST_INVALID;
	}

	if (!design_machine_idle())
		return DESIGN_REQUEST_BUSY;

	bool queued = false;
	DESIGN_LOCK();
	if (!designPending) {
		for (int i = 0; i < count; i++)
			designPendingBlocks[i] = blocks[i];
		designPendingCount = count;
		designPending = true;
		queued = true;
	}
	DESIGN_UNLOCK();

	return queued ? DESIGN_REQUEST_OK : DESIGN_REQUEST_BUSY;
}

DesignRequestResult design_request_source(uint8_t source)
{
	if (!design_source_known(source))
		return DESIGN_REQUEST_INVALID;

	if (!design_machine_idle())
		return DESIGN_REQUEST_BUSY;

	bool queued = false;
	DESIGN_LOCK();
	if (!designPending) {
		designPendingIsSource = true;
		designPendingSource = source;
		designPendingCount = 0;
		designPending = true;
		queued = true;
	}
	DESIGN_UNLOCK();

	return queued ? DESIGN_REQUEST_OK : DESIGN_REQUEST_BUSY;
}

void design_service_pending(void)
{
	if (!designPending)
		return;

	static PatternBlock blocks[MAX_BLOCKS];
	int count = 0;
	bool apply_source = false;
	uint8_t source = DESIGN_SOURCE_USER;
	DESIGN_LOCK();
	if (designPending) {
		count = designPendingCount;
		apply_source = designPendingIsSource;
		source = designPendingSource;
		for (int i = 0; i < count; i++)
			blocks[i] = designPendingBlocks[i];
		designPending = false;
		designPendingIsSource = false;
	}
	DESIGN_UNLOCK();

	if (apply_source) {
		design_source_apply(source);
		return;
	}

	if (count <= 0)
		return;

	if (!design_machine_idle()) {
		designLastState = DESIGN_UPDATE_DROPPED;
		designLastStateMs = millis();
		Serial.println(
		    "[DESIGN] web update dropped: machine is moving");
		return;
	}

	coil_release_active();
	display_box_number(-1);

	DESIGN_LOCK();
	for (int i = 0; i < count; i++)
		design_spec[i] = blocks[i];
	spec_count = count;
	DESIGN_UNLOCK();

	const bool saved = design_save_flash();

	if (!decompress_pattern()) {
		Serial.println(
		    "[DESIGN] web design could not expand; restoring default");
		design_load_default();
		decompress_pattern();
	}

	current_pick_index = 0;
	picks_woven = 0;
	virtual_crank_angle = 0;
	pick_incremented_flag = true;
	last_switch_state = sensor_encoder_is_high();
	last_degree_ms = millis();
	mark_run_state_dirty();
	update_outputs(current_pick_index);

	designLastState = saved ? DESIGN_UPDATE_OK : DESIGN_UPDATE_FLASH_FAILED;
	designLastStateMs = millis();
	Serial.printf(
	    "[DESIGN] web update applied: %d blocks, %d picks, flash %s\n",
	    spec_count, total_picks, saved ? "ok" : "FAILED");
	design_show_notice(saved);
}

bool design_update_pending(void)
{
	return designPending;
}

int design_snapshot(PatternBlock *out, int max)
{
	if (!out || max <= 0)
		return 0;

	DESIGN_LOCK();
	int count = spec_count;
	if (count > max)
		count = max;
	for (int i = 0; i < count; i++)
		out[i] = design_spec[i];
	DESIGN_UNLOCK();

	return count;
}

DesignUpdateState design_update_state(void)
{
	return designLastState;
}

uint32_t design_update_age_ms(void)
{
	return (uint32_t)(millis() - designLastStateMs);
}

/** Handle the operator menu for reviewing or replacing the active design. */
void run_menu()
{
	/* Only the 4-line menu redraws on demand; the 16x2 popup is drawn
	 * by lcd_menu_select() each time it is entered. */
	bool dirty = true;

	while (true) {
#if DROPBOX_LCD_16X2
		/* The 16x2 variant owns the popup, scrolling and selection. */
		const int choice = lcd_menu_select();
		if (choice == LCD_MENU_SERVICE) {
			service_mode();
			continue;
		}
		if (choice < 0)
			return;
		char k = (char)('1' + choice);
#else
		if (dirty) {
			lcd_show_menu(DROPBOX_FEATURE_OTA);
			dirty = false;
		}

		char k = keypad_get_key();
		if (service_chord_feed(k)) {
			service_mode();
			dirty = true;
			continue;
		}
#endif
		if (k == '*')
			return;

		else if (k == '1') {
			design_view();
			dirty = true;
		} else if (k == '2') {
			if (!program_design(-1)) {
				/* Cancelled: the design and run position are
				 * untouched, so stay in the menu like the
				 * current-design view does. */
				dirty = true;
				continue;
			}
			if (!decompress_pattern()) {
				lcd_show_design_error("Using default");
				delay(1200);
				design_load_default();
				decompress_pattern();
			}
			/* The new design is live from pick 1; keep the menu
			 * open like the current-design view does after a save. */
			current_pick_index = 0;
			picks_woven = 0;
			virtual_crank_angle = 0;
			pick_incremented_flag = true;
			last_switch_state = sensor_encoder_is_high();
			mark_run_state_dirty();
			update_outputs(current_pick_index);
			dirty = true;
			continue;
		} else if (k == '3') {
#if DROPBOX_FEATURE_OTA
			lcd_show_ota_screen(LCD_OTA_CONFIRM);
			char confirm = keypad_wait_key();
			if (confirm == 'A') {
				coil_release_active();
#if defined(ARDUINO_ARCH_ESP32)
				Serial.printf("[OTA] heap free: %u, psram free: %u (before portal)\n",
					      (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getFreePsram());
#endif
				lcd_show_ota_screen(LCD_OTA_PORTAL_STARTING);
				if (!wifi_portal_start()) {
					Serial.println(
					    "[Wi-Fi] Could not start the setup portal task");
					lcd_show_ota_screen(LCD_OTA_PORTAL_FAILED);
					keypad_wait_key();
				} else {
					vTaskDelay(pdMS_TO_TICKS(3000));
					lcd_show_ota_screen(LCD_OTA_PORTAL_STARTED);
					keypad_wait_key();
				}
				dirty = true;
			} else {
				dirty = true;
			}
#else
			ui_error("Coming soon");
			dirty = true;
#endif
		}
		if (k == 0)
			delay(1);
	}
}

/** Update both the BCD display and LCD for the selected pick. */
void update_outputs(int pattern_index)
{
#if DROPBOX_FEATURE_LCD_VERBOSE_LOG
    Serial.printf(
        "[LCD DEBUG] update_outputs called: index=%d\n",
        pattern_index
    );
#endif

    int box_number = shuttle_pattern[pattern_index];
    display_box_number(box_number);

#if DROPBOX_FEATURE_LCD_VERBOSE_LOG
    Serial.println("[LCD DEBUG] Calling lcd_show_status()");
#endif

    lcd_show_status(pattern_index,
		    machine_state == ST_RUN && !design_machine_idle());

#if DROPBOX_FEATURE_LCD_VERBOSE_LOG
    Serial.println("[LCD DEBUG] lcd_show_status() completed");
#endif
}

/* Last box applied to the coils; set from the display at boot. */
static int box_set = -1;
/* True between a coil charge and the sensor release that confirms it. */
static bool box_change_pending = false;

/* Coil bit mask (1 = A, 2 = B) -> name used in the serial log. */
static const char *coil_label(int bits)
{
	switch (bits) {
	case 1:
		return "A";
	case 2:
		return "B";
	case 3:
		return "A+B";
	default:
		return "no pulse";
	}
}

/* Apply the reference move logic when the screen box differs from the box
 * last sent to the coils. Runs only on the HIGH->LOW edge.
 * Returns the coil mask that was energized (0 = no coil charged). */
static int apply_wanted_box(void)
{
	if (total_picks <= 0)
		return 0;

	const int wanted = shuttle_pattern[current_pick_index];
	if (wanted == box_set)
		return 0;

	coil_release_active();
	const int bits = coil_apply_transition(box_set, wanted);

	Serial.printf("[BOX] coil %d -> %d  %s\n", box_set, wanted,
		      coil_label(bits));
	box_set = wanted;
	return bits;
}

/** Jump to the first pick of the next (+1) or previous (-1) block.
 *  The coils are left alone; the next sensor edge applies the box. */
static void jump_block(int direction)
{
	if (total_picks <= 0)
		return;

	const int pos = shuttle_set_pos[current_pick_index];
	const int len = shuttle_set_len[current_pick_index];

	int target;
	if (direction > 0) {
		target = current_pick_index + (len - pos) + 1;
	} else {
		const int start = current_pick_index - (pos - 1);
		const int prev_last = wrap_pick(start - 1);
		target = prev_last - (shuttle_set_len[prev_last] - 1);
	}

	current_pick_index = wrap_pick(target);
	virtual_crank_angle = 0;
	pick_incremented_flag = true;
	mark_run_state_dirty();

	Serial.printf("[JOG %s BOX] now at pick %d/%d (BOX %d)\n",
		      direction < 0 ? "PREV" : "NEXT", current_pick_index + 1,
		      total_picks, shuttle_pattern[current_pick_index]);

	update_outputs(current_pick_index);
}

/** Move the selected pick forward or backward and refresh persisted state. */
void jog_pick(int delta)
{
	if (total_picks <= 0)
		return;

	current_pick_index = wrap_pick(current_pick_index + delta);

	picks_woven += delta;
	if (picks_woven < 0)
		picks_woven = 0;

	virtual_crank_angle = 0;
	pick_incremented_flag = true;
	mark_run_state_dirty();

	Serial.printf("[JOG %s] now at pick %d/%d (BOX %d)\n",
		      delta < 0 ? "BACK" : "FWD ", current_pick_index + 1,
		      total_picks, shuttle_pattern[current_pick_index]);

	update_outputs(current_pick_index);
}

/** Jump to an absolute pick (1-based); picks_woven is left alone because
 *  navigation is not weaving. */
static void jump_to_pick(int pick)
{
	if (total_picks <= 0)
		return;
	if (pick < 1)
		pick = 1;
	if (pick > total_picks)
		pick = total_picks;

	current_pick_index = wrap_pick(pick - 1);
	virtual_crank_angle = 0;
	pick_incremented_flag = true;
	mark_run_state_dirty();
	Serial.printf("[JOG] jumped to pick %d/%d (BOX %d)\n",
		      current_pick_index + 1, total_picks,
		      shuttle_pattern[current_pick_index]);
	update_outputs(current_pick_index);
}

/* Web run-screen keys. The web task only queues; loop() presses them, so the
 * coils, pick index and LCD stay on the machine task like the keypad. */
#define PANEL_CMD_QUEUE_LEN 8
/* A queued key older than this is dropped: a menu keeps loop() blocked, and a
 * web press must not replay long after the operator moved on. */
#define PANEL_CMD_MAX_AGE_MS 1000

typedef struct {
	uint8_t cmd;
	uint16_t value;
	uint32_t ms;
} panel_cmd_t;

static volatile panel_cmd_t panel_cmd_queue[PANEL_CMD_QUEUE_LEN];
static volatile uint8_t panel_cmd_head;
static volatile uint8_t panel_cmd_tail;
#if defined(ARDUINO_ARCH_ESP32)
static portMUX_TYPE panel_cmd_mux = portMUX_INITIALIZER_UNLOCKED;
#endif

bool panel_command_post(uint8_t cmd, uint16_t value)
{
	if (cmd < PANEL_CMD_JOG_FWD || cmd > PANEL_CMD_PICK_AT)
		return false;

#if defined(ARDUINO_ARCH_ESP32)
	portENTER_CRITICAL(&panel_cmd_mux);
#endif
	const uint8_t next =
	    (uint8_t)((panel_cmd_head + 1) % PANEL_CMD_QUEUE_LEN);
	const bool queued = next != panel_cmd_tail;
	if (queued) {
		panel_cmd_queue[panel_cmd_head].cmd = cmd;
		panel_cmd_queue[panel_cmd_head].value = value;
		panel_cmd_queue[panel_cmd_head].ms = millis();
		panel_cmd_head = next;
	}
#if defined(ARDUINO_ARCH_ESP32)
	portEXIT_CRITICAL(&panel_cmd_mux);
#endif
	return queued;
}

/** Run queued web key presses. The panel keys only act on the running screen,
 *  so a command that arrives in any other state is dropped. */
static void panel_command_service(void)
{
	while (panel_cmd_tail != panel_cmd_head) {
		const uint8_t cmd = panel_cmd_queue[panel_cmd_tail].cmd;
		const uint16_t value = panel_cmd_queue[panel_cmd_tail].value;
		const uint32_t queued_ms = panel_cmd_queue[panel_cmd_tail].ms;
		panel_cmd_tail =
		    (uint8_t)((panel_cmd_tail + 1) % PANEL_CMD_QUEUE_LEN);
		if (machine_state != ST_RUN ||
		    (uint32_t)(millis() - queued_ms) > PANEL_CMD_MAX_AGE_MS)
			continue;
		switch (cmd) {
		case PANEL_CMD_JOG_FWD:
			jog_pick(+1);
			break;
		case PANEL_CMD_JOG_BACK:
			jog_pick(-1);
			break;
		case PANEL_CMD_BLOCK_NEXT:
			jump_block(+1);
			break;
		case PANEL_CMD_BLOCK_PREV:
			jump_block(-1);
			break;
		case PANEL_CMD_PICK_FIRST:
			jump_to_pick(1);
			break;
		case PANEL_CMD_PICK_AT:
			jump_to_pick((int)value);
			break;
		}
	}
}

#if defined(ARDUINO_ARCH_ESP32)
/** Name the reset cause so a crash is distinguishable from a normal restart. */
static const char *reset_reason_name(esp_reset_reason_t reason)
{
	switch (reason) {
	case ESP_RST_POWERON:
		return "POWERON";
	case ESP_RST_EXT:
		return "EXT_PIN";
	case ESP_RST_SW:
		return "SW (esp_restart)";
	case ESP_RST_PANIC:
		return "PANIC";
	case ESP_RST_INT_WDT:
		return "INT_WDT";
	case ESP_RST_TASK_WDT:
		return "TASK_WDT";
	case ESP_RST_WDT:
		return "OTHER_WDT";
	case ESP_RST_DEEPSLEEP:
		return "DEEPSLEEP";
	case ESP_RST_BROWNOUT:
		return "BROWNOUT";
	case ESP_RST_SDIO:
		return "SDIO";
	case ESP_RST_USB:
		return "USB";
	case ESP_RST_JTAG:
		return "JTAG";
	case ESP_RST_EFUSE:
		return "EFUSE";
	case ESP_RST_PWR_GLITCH:
		return "PWR_GLITCH";
	case ESP_RST_CPU_LOCKUP:
		return "CPU_LOCKUP";
	default:
		return "UNKNOWN";
	}
}
#endif

/** Initialize the selected board, interfaces, design, and run position. */
void setup()
{
	board_rs485_idle();

	Serial.begin(115200);
    delay(2000);

#if defined(ARDUINO_USB_MODE) && ARDUINO_USB_MODE && \
    defined(ARDUINO_USB_CDC_ON_BOOT) && ARDUINO_USB_CDC_ON_BOOT
	// Don't let a non-draining USB host stall loop() for ~2 s per print
	Serial.setTxTimeoutMs(0);
#endif
	log_buffer_init();
	/* Recover the last stored sequence before the first line is logged so
	 * flash history and live lines share one sequence across reboots. */
	const uint32_t log_last_seq = flash_log_init();
	log_buffer_seed(log_last_seq);
	flash_log_start();
	Serial.println("\n=================================================");
	Serial.printf("[DEBUG] setup() running on core %d\n", DROPBOX_CORE_ID());
	if (flash_log_ready())
		Serial.printf("[LOG] Flash log: %lu KB, boot #%lu, last seq %lu\n",
			      (unsigned long)(flash_log_capacity_bytes() / 1024),
			      (unsigned long)flash_log_boot_number(),
			      (unsigned long)log_last_seq);
	else
		Serial.println("[LOG] Flash log unavailable; RAM ring only");
#if defined(ARDUINO_ARCH_ESP32)
	const esp_reset_reason_t boot_reason = esp_reset_reason();
	const esp_partition_t *run_slot = esp_ota_get_running_partition();
	Serial.printf("[BOOT] reset reason: %s (%d), flash %u KB, slot %s @0x%06X\n",
		      reset_reason_name(boot_reason), (int)boot_reason,
		      (unsigned)(ESP.getFlashChipSize() / 1024),
		      run_slot ? run_slot->label : "?",
		      run_slot ? (unsigned)run_slot->address : 0u);
#endif
#if defined(RS485_TX_PIN) && defined(RS485_RX_PIN)
	Serial.printf("[RS485] TX=%d held at 0, RX=%d input\n", RS485_TX_PIN,
		      RS485_RX_PIN);
#endif

	// uint32_t t0 = millis();
	// // Wait for CDC serial with yield so the watchdog stays fed.
	// while (!Serial && millis() - t0 < 2000) {
	// 	delay(1);
	// }

	board_init_gpio();
	hb_blink(3, 120);
	bcd_init();
	lcd_init();
	lcd_show_boot();
#if DROPBOX_FEATURE_WARP_SENSE
	if (warp_sense_init())
		Serial.printf("[WARP] sensor on GPIO %d (switch to GND, idle HIGH)\n",
			      WARP_SENSE_PIN);
#endif
#if DROPBOX_FEATURE_WEFT_SENSE
	if (weft_sense_init())
		Serial.printf("[WEFT] sensor on GPIO %d (switch to GND, idle HIGH)\n",
			      WEFT_SENSE_PIN);
#endif
#if DROPBOX_FEATURE_RUNSTATE_STORAGE
	#if !DROPBOX_FEATURE_LCD
		if (!board_i2c_init()) {
			Serial.println("[I2C] Bus initialization failed");
		}
	#endif
	i2c_scan();
	const EepromSelfTestResult eeprom_result = eeprom_self_test();
	lcd_show_boot_status(storage_status_text(eeprom_result));
#endif
#if DROPBOX_OTA_PORTAL_ON_BOOT && DROPBOX_FEATURE_OTA && \
    defined(ARDUINO_ARCH_ESP32)
	if (wifi_portal_start())
		Serial.println("[WiFi] Portal up at boot (test build)");
	else
		Serial.println("[WiFi] Could not start the portal task");
#endif
#if DROPBOX_FEATURE_OTA && defined(ARDUINO_ARCH_ESP32)
	if (ota_booted_from_update()) {
		Serial.println("[OTA] running a freshly installed image");
		lcd_show_firmware_updated();
		delay(3000);
	}

#endif

	keypad_init();
	Serial.println("\n=================================================");
	Serial.printf("  %s -- 4x4 KEYPAD + CD4511 + \n",
		      DROPBOX_PRODUCT_NAME);
#if DROPBOX_FEATURE_FIRMWARE_VERSION
	Serial.printf("  Firmware version: %s\n", DROPBOX_FIRMWARE_VERSION);
#endif
	Serial.println("=================================================");

	// if (!board_filesystem_init())
	// 	Serial.println("[FILESYSTEM] Storage unavailable");

	bool design_loaded = false;
	if (!board_storage_init(service_settings_addr() +
				service_settings_bytes)) {
		Serial.println(
		    "[FLASH] EEPROM emulation initialization failed; using default design");
	} else {
		service_settings_load();
#if DROPBOX_FEATURE_DESIGN_STORAGE
		design_loaded =
		    design_source_load(service_settings_design_source());
#endif
	}
	if (!design_loaded) {
		design_load_default();
	Serial.println("[FLASH] Using built-in default design");
	}

	if (!decompress_pattern()) {
		lcd_show_design_error("Empty or too long");
		Serial.println("[FATAL] Design invalid. Halting.");
		while (true) {
		}
	}

	Serial.printf("[SYSTEM] Decompressed: %d picks loaded.\n", total_picks);
	Serial.println("[KEYS] B=back  A=fwd  5/6=box  0=goto 1  #=menu\n");

	/* Restore position only; every boot starts in ST_RUN. */
bool no_saved_position = false;
bool eeprom_read_failed = false;
int restored_box = 0;

#if DROPBOX_FEATURE_RUNSTATE_STORAGE
RunStateInfo run_info;
switch (runstate_load_latest(&run_info)) {
case RUNSTATE_LOAD_FOUND:
    if (current_pick_index < 0 ||
        current_pick_index >= total_picks) {
        Serial.printf("[%s] saved pick index doesn't fit this design; "
                      "resetting to pick 1\n",
                      DROPBOX_STORAGE_NAME);
        current_pick_index = 0;
        picks_woven = 0;
    } else if (run_info.pending_box_change) {
        /* The release after the coil charge was never recorded, so the
         * box position is unknown. Rewind one pick; the next HIGH->LOW
         * edge repeats the same box transition. */
        current_pick_index = current_pick_index > 0
                                 ? current_pick_index - 1
                                 : total_picks - 1;
        if (picks_woven > 0)
            picks_woven--;
        restored_box = run_info.prev_box;
        Serial.printf("[RECOVER] box change not confirmed; rewound "
                      "to pick %d BOX %d\n",
                      current_pick_index + 1, restored_box);
    } else {
        restored_box = run_info.box_set;
    }
    if (restored_box < 1 || restored_box > 4)
        restored_box = 0;
    break;

case RUNSTATE_LOAD_NO_RECORD:
    current_pick_index = 0;
    picks_woven = 0;
    no_saved_position = true;
    break;

case RUNSTATE_LOAD_READ_FAILED:
    current_pick_index = 0;
    picks_woven = 0;
    eeprom_read_failed = true;
    break;
}
#endif


machine_state = ST_RUN;
virtual_crank_angle = 0;
pick_incremented_flag = true;
last_switch_state = sensor_encoder_is_high();
mark_run_state_dirty();
update_outputs(current_pick_index);

/* Seed the coil register from the resumed box; no coil is pulsed here. */
if (restored_box > 0)
	box_set = restored_box;
else
	box_set = shuttle_pattern[current_pick_index];
runstate_set_coil_state(false, (uint8_t)box_set, (uint8_t)box_set);
box_change_pending = false;
Serial.printf("[BOOT] pick %d/%d  BOX %d\n", current_pick_index + 1,
	      total_picks, box_set);

if (eeprom_read_failed) {
    lcd_show_status_line(
        storage_status_text(EEPROM_SELF_TEST_READ_FAILED));
    update_outputs(current_pick_index);
} else if (no_saved_position) {
    lcd_show_status_line("No last Memory");
    update_outputs(current_pick_index);
}
	ms_per_degree =
	    (uint32_t)((60.0f / SIMULATION_RPM) * 1000.0f / 360.0f + 0.5f);
	if (ms_per_degree < 1)
		ms_per_degree = 1;
	last_degree_ms = millis();
}

/** Process one non-blocking machine-control iteration and pending save. */
void loop()
{
	static bool core_printed = false;
	if (!core_printed) {
		core_printed = true;
		Serial.printf("[DEBUG] loop() running on core %d\n", DROPBOX_CORE_ID());
	}
	design_track_idle();
	design_service_pending();
	panel_command_service();
	if (designNoticeUntilMs &&
	    (int32_t)(millis() - designNoticeUntilMs) >= 0) {
		designNoticeUntilMs = 0;
		if (machine_state != ST_JAM)
			update_outputs(current_pick_index);
	}
#if DROPBOX_FEATURE_WARP_SENSE || DROPBOX_FEATURE_WEFT_SENSE
	if (sensorNoticeUntilMs &&
	    (int32_t)(millis() - sensorNoticeUntilMs) >= 0) {
		sensorNoticeUntilMs = 0;
		if (machine_state != ST_JAM)
			update_outputs(current_pick_index);
	}
#endif
	switch (machine_state) {
	case ST_RUN:
		hb_pattern(40, 960);
		break;
	case ST_JAM:
		hb_pattern(120, 120);
		break;
	}
#if DROPBOX_FEATURE_SAFETY_SENSOR
	if (sensor_safety_is_active() && machine_state != ST_JAM) {
		machine_state = ST_JAM;
		coil_release_active();
		display_box_number(-1);
		lcd_show_jam();
		mark_run_state_dirty();
		Serial.printf(
		    "[ALARM] SHUTTLE JAM at pick %d. Clear SEN_1 input.\n",
		    current_pick_index + 1);
	}

#endif

	/* TEST: print each warp/weft switch edge so the input can be checked
	 * by hand. Remove when the real yarn sensing logic is added. */
#if DROPBOX_FEATURE_WARP_SENSE
	static int warp_last = -1;
	bool warp_active;
	if (warp_sense_read(&warp_active) && (int)warp_active != warp_last) {
		warp_last = warp_active;
		Serial.printf("[WARP] %s\n",
			      warp_active ? "active (LOW)" : "idle (HIGH)");
#if DROPBOX_FEATURE_LCD
		if (machine_state != ST_JAM) {
			lcd_show_popup("WARP SENSOR",
				       warp_active ? "INPUT IN" : "INPUT OUT");
			sensorNoticeUntilMs = millis() + 1200;
		}
#endif
	}
#endif
#if DROPBOX_FEATURE_WEFT_SENSE
	static int weft_last = -1;
	bool weft_active;
	if (weft_sense_read(&weft_active) && (int)weft_active != weft_last) {
		weft_last = weft_active;
		Serial.printf("[WEFT] %s\n",
			      weft_active ? "active (LOW)" : "idle (HIGH)");
#if DROPBOX_FEATURE_LCD
		if (machine_state != ST_JAM) {
			lcd_show_popup("WEFT SENSOR",
				       weft_active ? "INPUT IN" : "INPUT OUT");
			sensorNoticeUntilMs = millis() + 1200;
		}
#endif
	}
#endif

	switch (machine_state) {
#if DROPBOX_FEATURE_SAFETY_SENSOR
	case ST_JAM:
		if (!sensor_safety_is_active()) {
			machine_state = ST_RUN;
			virtual_crank_angle = 0;
			pick_incremented_flag = true;
			last_switch_state = sensor_encoder_is_high();
			mark_run_state_dirty();
			Serial.println("[SYSTEM] Jam cleared. Resuming RUN.");
			update_outputs(current_pick_index);
		}
		break;
#endif
	case ST_RUN: {
		char k = keypad_get_key_repeat();
		if (k == '#') {
			/* The menu suspends pick handling, so it stays closed
			 * while the loom is moving. Idle = no pick for 2 s. */
			if (!loom_idle()) {
				Serial.println(
				    "[INPUT REJECTED] menu locked: loom moving");
				break;
			}
			run_menu();
			virtual_crank_angle = 0;
			pick_incremented_flag = true;
			last_degree_ms = millis();
			if (sensor_encoder_is_high()) {
				coil_release_active();
			}
			last_switch_state = sensor_encoder_is_high();
			Serial.printf(
			    "[SYSTEM] Menu closed -- resuming RUN at pick %d\n",
			    current_pick_index + 1);
			update_outputs(current_pick_index);
			break;
		} else if (k == 'B') {
			jog_pick(-1);
			break;
		} else if (k == 'A') {
			jog_pick(+1);
			break;
		} else if (k == '0') {
			jump_to_pick(1);
			break;
		} else if (k == 'L') {
			jump_block(-1);
			break;
		} else if (k == 'R') {
			jump_block(+1);
			break;
		}

#if DROPBOX_FEATURE_AUTO_SIMULATION
		uint32_t now = millis();
		if ((uint32_t)(now - last_degree_ms) >= ms_per_degree) {
			last_degree_ms += ms_per_degree;

			virtual_crank_angle++;
			if (virtual_crank_angle >= 360)
				virtual_crank_angle = 0;

			if (virtual_crank_angle == 240) {
				Serial.printf(
				    "Angle:240 | Pick %d/%d -> BOX %d\n",
				    current_pick_index + 1, total_picks,
				    shuttle_pattern[current_pick_index]);
				update_outputs(current_pick_index);
			}
			if (virtual_crank_angle == 0 &&
			    !pick_incremented_flag) {
				current_pick_index =
				    wrap_pick(current_pick_index + 1);
				picks_woven++;
				pick_incremented_flag = true;
				mark_run_state_dirty();
			}
			if (virtual_crank_angle > 10)
				pick_incremented_flag = false;
		}
#else
		bool cur = sensor_encoder_is_high();
		if (last_switch_state == true && cur == false) {

			if (!sensor_encoder_is_high()) {
				Serial.printf("High to low  (metal in -> pick)\n");

				current_pick_index =
				    wrap_pick(current_pick_index + 1);
				picks_woven++;
				mark_run_state_dirty();

				const int prev_box = box_set;
				const int coil_bits = apply_wanted_box();
				update_outputs(current_pick_index);
				box_change_pending = coil_bits != 0;
				runstate_set_coil_state(box_change_pending,
							(uint8_t)box_set,
							(uint8_t)prev_box);
                 
				#if DROPBOX_FEATURE_RUNSTATE_STORAGE
				if (run_state_dirty && runstate_save()) {
					run_state_dirty = false;
				}
				#endif
			}
		} else if (last_switch_state == false && cur == true) {
			Serial.printf("low to High  (metal out -> release)\n");
			const int released = coil_release_active();
			if (released)
				Serial.printf("[COIL] released %s\n",
					      coil_label(released));
#if DROPBOX_FEATURE_RUNSTATE_STORAGE
			/* Record the release: this is the only proof that the
			 * box change finished, so boot must not rewind it. */
			if (box_change_pending) {
				box_change_pending = false;
				runstate_set_coil_state(false,
							(uint8_t)box_set,
							(uint8_t)box_set);
				if (runstate_save())
					run_state_dirty = false;
			}
#endif
		}
		last_switch_state = cur;
#endif
		break;
	}
	default:
		Serial.printf("Invalid case :%d", machine_state);
	}

	/* Redraw the status screen when the loom transitions between
	 * running and idle, since no pick change will trigger it. */
	static bool lcd_shown_running = true;
	const bool loom_running =
	    machine_state == ST_RUN && !design_machine_idle();
	if (loom_running != lcd_shown_running) {
		lcd_shown_running = loom_running;
		if (machine_state == ST_RUN)
			update_outputs(current_pick_index);
	}

#if DROPBOX_FEATURE_RUNSTATE_STORAGE
	if (run_state_dirty) {
		if (runstate_save())
			run_state_dirty = false;
	}
#endif

#if DROPBOX_FEATURE_OTA && defined(ARDUINO_ARCH_ESP32)
	static bool ota_confirmed = false;
	static bool ota_confirm_message = false;
	static uint32_t ota_confirm_message_at = 0;
if (!ota_confirmed &&
    ota_booted_from_update() &&
    millis() >= 60000) {
    if (ota_confirm_boot()) {
        ota_confirmed = true;
        Serial.println("[OTA] Image confirmed; rollback cancelled");
        lcd_show_ota_result(true);
       ota_confirm_message = true;
		ota_confirm_message_at = millis();
    } else {
        ota_confirmed = true;
        Serial.println("[OTA] Could not confirm the running image");
        lcd_show_ota_result(false);
    }
}
	if (ota_confirm_message &&
	    millis() - ota_confirm_message_at >= 2000) {
		update_outputs(current_pick_index);
		ota_confirm_message = false;
	}
#endif
}