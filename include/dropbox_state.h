#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "feature_macros.h"
#include "board_config.h"
#include "platform_api.h"
#include "features/keypad/keypad.h"
#include "features/storage/packed_block.h"
typedef struct PatternBlock {
	uint8_t box;
	uint16_t picks;
} PatternBlock;

static inline void packed_block_from_pattern(PackedBlock *out,
					     const PatternBlock *in)
{
	packed_block_set_box(out, in->box);
	packed_block_set_picks(out, in->picks);
}

static inline void pattern_block_from_packed(PatternBlock *out,
					     const PackedBlock *in)
{
	out->box = packed_block_box(in);
	out->picks = packed_block_picks(in);
}

typedef struct DesignStorage {
	uint32_t magic;
	uint16_t version;
	uint16_t count;
	PatternBlock blocks[MAX_BLOCKS];
	uint32_t checksum;
} DesignStorage;
// to store the runstate in eeprom
typedef struct RunStateRecord {
	uint32_t magic;
	uint32_t seq;
	int32_t pick_index;
	long picks_woven;
	uint8_t state;
	uint8_t flags;
	uint8_t box_set;
	uint8_t prev_box;
	uint32_t checksum;
} RunStateRecord;

/* flags bit 0: a coil was energized for a box change that has not reached the
 * sensor release point yet; boot must decide whether to keep or rewind it. */
#define RUN_STATE_FLAG_BOX_PENDING 0x01

typedef enum MachineState { ST_RUN, ST_JAM } MachineState;

typedef enum DesignRequestResult {
	DESIGN_REQUEST_OK = 0,
	DESIGN_REQUEST_INVALID = 1,
	DESIGN_REQUEST_BUSY = 2
} DesignRequestResult;

typedef enum DesignUpdateState {
	DESIGN_UPDATE_NONE = 0,
	DESIGN_UPDATE_OK = 1,
	DESIGN_UPDATE_FLASH_FAILED = 2,
	DESIGN_UPDATE_DROPPED = 3
} DesignUpdateState;

#ifdef __cplusplus
extern "C" {
#endif

extern const size_t design_storage_bytes;
extern PackedBlock design_spec[MAX_BLOCKS];
extern int spec_count;

extern uint32_t shuttle_block_start[MAX_BLOCKS + 1];
extern int total_picks;
extern int current_pick_index;
extern long picks_woven;
extern bool last_switch_state;
extern int virtual_crank_angle;
extern bool pick_incremented_flag;
extern uint32_t ms_per_degree;
extern uint32_t last_degree_ms;
extern MachineState machine_state;
/** True while picks are advancing (state RUN and not idle). */
bool loom_running_live(void);
/** True when no pick has advanced for the idle timeout. */
bool loom_idle(void);
/** Return the human-readable name for a box number. */
const char *box_label(int box);
/** Copy the built-in pattern into the active design. */
void design_load_default(void);
/** Return the total number of picks in the active design. */
int design_total_picks(void);
/** Build cumulative pick offsets for the active block design. */
bool decompress_pattern(void);
/** Get the box and/or set position/length for a pick index. */
bool design_pick_info(int index, uint8_t *box, uint16_t *set_pos,
		      uint16_t *set_len);
/** Wrap an arbitrary pick index into the active pattern's valid range. */
int wrap_pick(int i);
/** Print the active design to the serial console. */
void design_print_serial(void);
/** Display and log an operator input error. */
void ui_error(const char *msg);
/** Collect a replacement pattern from the operator and save it.
 *  start_view -1 = new design; >= 0 = edit that saved block.
 *  Returns false when the operator cancelled; the design is unchanged. */
bool program_design(int start_view);
/** Show the active design until the operator exits. */
void design_view(void);
/** Validate and queue a replacement design for the machine loop to apply. */
DesignRequestResult design_request_update(const PatternBlock *blocks,
					  int count);
/** Queue a design-source switch (DESIGN_SOURCE_USER/FACTORY). The machine
 *  loop loads that design and resets to pick 1 without a restart. */
DesignRequestResult design_request_source(uint8_t source);
/** Apply a queued design; called from the machine loop only. */
void design_service_pending(void);
/** Copy the active design blocks; returns the number copied. */
int design_snapshot(PatternBlock *out, int max);
/** Outcome of the most recent queued design update. */
DesignUpdateState design_update_state(void);
/** Milliseconds since that outcome. */
uint32_t design_update_age_ms(void);
/** True while a web design request is queued and not yet applied. */
bool design_update_pending(void);
/** Panel keys the web page may press on the running screen. */
#define PANEL_CMD_JOG_FWD 1
#define PANEL_CMD_JOG_BACK 2
#define PANEL_CMD_BLOCK_NEXT 3
#define PANEL_CMD_BLOCK_PREV 4
#define PANEL_CMD_PICK_FIRST 5
#define PANEL_CMD_PICK_AT 6
/** Queue one panel command for the machine loop; value is the 1-based pick
 *  for PANEL_CMD_PICK_AT and 0 otherwise. False when the queue is full; the
 *  web handler turns that into a retryable error. */
bool panel_command_post(uint8_t cmd, uint16_t value);
/** Handle the operator menu for reviewing or replacing the design. */
void run_menu(void);
/** Refresh the displays for the selected pattern entry. */
void update_outputs(int pattern_index);
/** Move the selected pick and refresh persisted state. */
void jog_pick(int delta);

#ifdef __cplusplus
}
#endif

/** Initialize the selected board and application state. */
void setup(void);
/** Process one machine-control iteration. */
void loop(void);
