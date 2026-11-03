#pragma once

#include "../../dropbox_state.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Feed one menu key to the hidden L -> R service chord detector.
 *  Returns true exactly once, when the operator completes the chord
 *  while the loom is idle. */
bool service_chord_feed(char key);
/** Run the PIN gate and then the service menu. */
void service_mode(void);

#ifdef __cplusplus
}
#endif
