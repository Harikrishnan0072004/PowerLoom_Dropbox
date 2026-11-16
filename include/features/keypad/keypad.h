#pragma once

#include <Arduino.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "../../feature_macros.h"

#ifdef __cplusplus
extern "C" {
#endif

extern const char keymap[KP_ROWS][KP_COLS];

void keypad_init(void);
char keypad_get_key(void);
char keypad_get_key_repeat(void);
char keypad_wait_key(void);

/* Backend hooks, selected by DROPBOX_FEATURE_KEYPAD_TTP229. */
void keypad_matrix_init(void);
char keypad_matrix_scan_raw(void);
void keypad_ttp229_init(void);
char keypad_ttp229_scan_raw(void);

#ifdef __cplusplus
}
#endif
