#pragma once

#include "../../dropbox_state.h"

#ifdef __cplusplus
extern "C" {
#endif

#if DROPBOX_FEATURE_RUNSTATE_EEPROM
extern bool run_state_dirty;
#endif

#if DROPBOX_FEATURE_DESIGN_STORAGE
extern const size_t design_storage_bytes;
/** Persist the active design through the board's EEPROM emulation. */
bool design_save_flash(void);
/** Load and validate the saved design before making it active. */
bool design_load_flash(void);
#else
/** Report that design persistence is unavailable when disabled. */
inline bool design_save_flash(void)
{
	return false;
}
/** Report that no saved design is available when persistence is disabled. */
inline bool design_load_flash(void)
{
	return false;
}
#endif
typedef enum {
    RUNSTATE_LOAD_FOUND,
    RUNSTATE_LOAD_NO_RECORD,
    RUNSTATE_LOAD_READ_FAILED
} RunStateLoadResult;

/** Coil state carried in the newest run-state record. */
typedef struct RunStateInfo {
	bool pending_box_change;
	uint8_t box_set;
	uint8_t prev_box;
} RunStateInfo;

typedef enum {
    EEPROM_SELF_TEST_WRITE_FAILED,
    EEPROM_SELF_TEST_READ_FAILED,
    EEPROM_SELF_TEST_OK
} EepromSelfTestResult;

#if DROPBOX_FEATURE_RUNSTATE_EEPROM
/** Mark the current run position for persistence on the next loop pass. */
void mark_run_state_dirty(void);

EepromSelfTestResult eeprom_self_test(void);
/** Append the current run position to the external EEPROM log. */
bool runstate_save(void);
/** Restore the newest valid run-position record from the external EEPROM. */
RunStateLoadResult runstate_load_latest(RunStateInfo *info);
/** Mirror the coil register into the next saved record. */
void runstate_set_coil_state(bool pending, uint8_t box_set, uint8_t prev_box);
#else
/** Ignore run-state dirty marks when run-state persistence is disabled. */
inline void mark_run_state_dirty(void) {}
/** Report that the external EEPROM self-test is unavailable. */
inline EepromSelfTestResult eeprom_self_test(void)
{
    return EEPROM_SELF_TEST_WRITE_FAILED;
}
/** Report that run-state persistence is disabled. */
inline bool runstate_save(void)
{
	return false;
}
/** Report that no run-state record is available when persistence is disabled.
 */
inline RunStateLoadResult runstate_load_latest(RunStateInfo *info)
{
	if (info != NULL) {
		info->pending_box_change = false;
		info->box_set = 0;
		info->prev_box = 0;
	}
    return RUNSTATE_LOAD_NO_RECORD;
}
/** Ignore coil state when run-state persistence is disabled. */
inline void runstate_set_coil_state(bool, uint8_t, uint8_t) {}
#endif

#ifdef __cplusplus
}
#endif
