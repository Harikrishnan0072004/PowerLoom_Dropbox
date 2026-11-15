/* Shared persistence interface. Backends live in their own files:
 *   eeprom_storage.c  external EEPROM + internal flash
 *   rtc_runstate.c    DS1307 NVRAM
 * The RUNSTATE feature macros choose exactly one backend. */
#pragma once

#include <stdio.h>

#include "../../dropbox_state.h"

#ifdef __cplusplus
extern "C" {
#endif

#if DROPBOX_FEATURE_RUNSTATE_STORAGE
extern bool run_state_dirty;
#endif

/* ESP32 targets keep every saved design in its own NVS blob (design_store.c).
 * Other boards keep one fixed record in the board EEPROM image. */
#if DROPBOX_FEATURE_DESIGN_STORAGE && defined(ARDUINO_ARCH_ESP32)
#define DROPBOX_DESIGN_STORE_NVS 1
#else
#define DROPBOX_DESIGN_STORE_NVS 0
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

/* The run-state backend is a compile-time choice, so user-facing text names
 * whichever one is actually built instead of assuming the EEPROM. */
#if DROPBOX_FEATURE_RUNSTATE_RTC
#define DROPBOX_STORAGE_NAME "RTC"
#elif DROPBOX_FEATURE_RUNSTATE_EEPROM
#define DROPBOX_STORAGE_NAME "EEprom"
#else
#define DROPBOX_STORAGE_NAME "Storage"
#endif

/** Self-test result as one short line that fits a 16x2 boot screen. */
static inline const char *storage_status_text(EepromSelfTestResult result)
{
	static char text[17];
	const char *state = "read err";
	if (result == EEPROM_SELF_TEST_OK)
		state = "OK";
	else if (result == EEPROM_SELF_TEST_WRITE_FAILED)
		state = "failed";
	snprintf(text, sizeof text, "%s %s", DROPBOX_STORAGE_NAME, state);
	return text;
}

#if DROPBOX_FEATURE_RUNSTATE_STORAGE
/** Mark the current run position for persistence on the next loop pass. */
void mark_run_state_dirty(void);

EepromSelfTestResult eeprom_self_test(void);
/** Append the current run position to the persistent run-state log. */
bool runstate_save(void);
/** Restore the newest valid run-position record from persistent storage. */
RunStateLoadResult runstate_load_latest(RunStateInfo *info);
/** Mirror the coil register into the next saved record. */
void runstate_set_coil_state(bool pending, uint8_t box_set, uint8_t prev_box);
#else
/** Ignore run-state dirty marks when run-state persistence is disabled. */
inline void mark_run_state_dirty(void) {}
/** Report that the run-state self-test is unavailable. */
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
