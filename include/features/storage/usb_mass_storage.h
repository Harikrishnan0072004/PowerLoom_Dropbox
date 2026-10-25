#pragma once

#include "../../dropbox_state.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Start the optional USB mass-storage design backend. */
bool usb_mass_storage_init(void);
/** Save design blocks to the optional USB design file. */
bool usb_design_save(const PatternBlock *blocks, size_t count);
/** Load design blocks from the optional USB design file. */
bool usb_design_load(PatternBlock *blocks, size_t capacity, size_t *count);

#ifdef __cplusplus
}
#endif
