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

#ifdef __cplusplus
}
#endif
