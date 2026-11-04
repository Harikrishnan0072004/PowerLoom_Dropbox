#pragma once

#include "../../dropbox_state.h"

#ifdef __cplusplus
extern "C" {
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

#ifdef __cplusplus
}
#endif
