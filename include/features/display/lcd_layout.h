#pragma once

#include "../../feature_macros.h"

/* Row placement for screens shared by both display sizes, so the app
 * code contains no per-size conditionals. */

#if DROPBOX_LCD_16X2
#define LCD_ROW_BANNER 0
#define LCD_ROW_VERSION 1
#define LCD_ROW_ERROR 1
#else
#define LCD_ROW_BANNER 1
#define LCD_ROW_VERSION 2
#define LCD_ROW_ERROR 3
#endif
