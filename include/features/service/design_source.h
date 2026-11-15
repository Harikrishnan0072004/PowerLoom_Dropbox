#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Source ids double as the storage slot: 0 is the design the editor saves
 * (d0), 1 is the built-in factory pattern, 2..16 are named slots d1..d15. */
#define DESIGN_SOURCE_SLOT_FIRST 2

/** True for a design id the firmware can load on this board. */
bool design_source_known(uint8_t source);

/** Storage slot behind a source id: -1 factory, -2 unknown, else 0..15. */
int design_source_slot(uint8_t source);

/** Load the design for `source` into design_spec; falls back to the built-in
 *  design when the slot is empty or damaged. Returns false on that fallback. */
bool design_source_load(uint8_t source);

/** Switch the running design to `source` and reset to pick 1. Must be called
 *  from the machine loop with the loom idle. Returns false when nothing was
 *  changed. */
bool design_source_apply(uint8_t source);

#ifdef __cplusplus
}
#endif
