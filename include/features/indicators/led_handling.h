#pragma once

#include "../../dropbox_state.h"

#ifdef __cplusplus
extern "C" {
#endif

#if DROPBOX_FEATURE_HEARTBEAT
/** Toggle the heartbeat LED using non-blocking on/off intervals. */
void hb_pattern(uint16_t on_ms, uint16_t off_ms);
/** Blink the heartbeat LED a fixed number of times during startup. */
void hb_blink(int times, int ms);
#else
inline void hb_pattern(uint16_t, uint16_t) {}
inline void hb_blink(int, int) {}
#endif

#if DROPBOX_FEATURE_BCD_DISPLAY
/** Configure the BCD decoder outputs and blank the display. */
void bcd_init(void);
/** Display a box number or blank the BCD decoder for invalid input. */
void display_box_number(int box);
#else
inline void bcd_init(void) {}
inline void display_box_number(int) {}
#endif

#if DROPBOX_FEATURE_COILS
/** Energize one selected box-transition output. */
void coil_pulse(uint8_t pin);
/** De-energize one selected box-transition output. */
void coil_release(uint8_t pin);
/** Release only the coils currently energized by a box transition.
 *  Returns what was released: 1 = A, 2 = B, 3 = A+B, 0 = nothing was on. */
int coil_release_active(void);
/** Pulse the coil(s) for a box-to-box move: 1-2 = A, 2-3 = A+B, 3-4 = B.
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
