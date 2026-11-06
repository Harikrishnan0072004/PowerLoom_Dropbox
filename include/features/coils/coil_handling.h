#pragma once

#include "../../dropbox_state.h"

#ifdef __cplusplus
extern "C" {
#endif

#if DROPBOX_FEATURE_COILS
/** Energize one selected box-transition output. */
void coil_pulse(uint8_t pin);
/** De-energize one selected box-transition output. */
void coil_release(uint8_t pin);
/** Release only the coils currently energized by a box transition.
 *  Returns what was released: 1 = A, 2 = B, 3 = A+B, 0 = nothing was on. */
int coil_release_active(void);
/** Pulse the coil(s) for a box-to-box move: 1-2 = A, 3-4 = A, 1-3 = B,
 *  2-4 = B, 2-3 = A+B, 1-4 = A+B.
 *  Returns the pulse as a bit mask: 1 = A, 2 = B, 3 = A+B, 0 = no pulse. */
int coil_apply_transition(int from_box, int to_box);
enum {
	BOX_0 = 0, // Un-defined
	BOX_1 = 1,
	BOX_2 = 2,
	BOX_3 = 3,
	BOX_4 = 4,
	BOX_5
};
#else
inline void coil_pulse(uint8_t) {}
inline void coil_release(uint8_t) {}
inline int coil_release_active(void) { return 0; }
inline int coil_apply_transition(int, int) { return 0; }
#endif

#ifdef __cplusplus
}
#endif
