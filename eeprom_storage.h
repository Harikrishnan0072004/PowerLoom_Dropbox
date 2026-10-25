#pragma once

#include "dropbox_state.h"

#if DROPBOX_FEATURE_RUNSTATE_EEPROM
extern bool run_state_dirty;
#endif

#if DROPBOX_FEATURE_DESIGN_STORAGE
extern const size_t DESIGN_STORAGE_BYTES;
/** Persist the active design through the board's EEPROM emulation. */
bool design_save_flash();
/** Load and validate the saved design before making it active. */
bool design_load_flash();
#else
/** Report that design persistence is unavailable when disabled. */
inline bool design_save_flash() { return false; }
/** Report that no saved design is available when persistence is disabled. */
inline bool design_load_flash() { return false; }
#endif

#if DROPBOX_FEATURE_RUNSTATE_EEPROM
/** Mark the current run position for persistence on the next loop pass. */
void mark_run_state_dirty();
/** Verify that the external run-state EEPROM is writable and readable. */
bool eeprom_self_test();
/** Append the current run position to the external EEPROM log. */
bool runstate_save();
/** Restore the newest valid run-position record from the external EEPROM. */
bool runstate_load_latest();
#else
/** Ignore run-state dirty marks when run-state persistence is disabled. */
inline void mark_run_state_dirty() {}
/** Report that the external EEPROM self-test is unavailable. */
inline bool eeprom_self_test() { return false; }
/** Report that run-state persistence is disabled. */
inline bool runstate_save() { return false; }
/** Report that no run-state record is available when persistence is disabled. */
inline bool runstate_load_latest() { return false; }
#endif
