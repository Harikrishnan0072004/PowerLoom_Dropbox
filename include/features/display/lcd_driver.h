#pragma once

#include "../../boot_banner.h"
#include "../../dropbox_state.h"
#include "../../firmware_version.h"
#include "lcd_layout.h"

#if DROPBOX_LCD_16X2
/** lcd_menu_select() result that asks the caller to open service mode. */
#define LCD_MENU_SERVICE (-2)
#endif

#ifdef __cplusplus
extern "C" {
#endif

/** One line of the two-row program-design block window. */
typedef struct {
	int block;     /**< 1-based block number shown on the line. */
	int box;       /**< 1..4, or 0 while the box is not chosen yet. */
	char picks[4]; /**< Four digit cells, ' ' for an empty cell. */
} LcdDesignRow;

/** OTA and setup-portal screens shown from the operator menu. */
typedef enum {
	LCD_OTA_CONFIRM,         /**< "Stop machine" prompt. */
	LCD_OTA_PORTAL_STARTING, /**< The portal task is starting. */
	LCD_OTA_PORTAL_FAILED,   /**< The portal could not start. */
	LCD_OTA_PORTAL_STARTED,  /**< Portal address details. */
} LcdOtaScreen;

#if DROPBOX_FEATURE_LCD
/** Scan the selected board's I2C bus and print responding addresses. */
void i2c_scan(void);
/** Initialize the selected board's I2C bus and LCD backpack. */
void lcd_init(void);
/** Turn the LCD backpack backlight on or off. */
void lcd_backlight_set(bool on);
/** Replace one LCD row with text padded to the full display width. */
void lcd_print_line(uint8_t row, const char *str);
/** Render current pick, set, and next-box information on the LCD.
 *  running is true when picks are advancing; the last column of the
 *  first row holds the run indicator. */
void lcd_show_status(int pattern_index, bool running);
/** Render the stopped-machine jam screen on the LCD. */
void lcd_show_jam(void);
/** Render the first-boot-after-OTA notice on the LCD. */
void lcd_show_firmware_updated(void);
/** Position and enable the blinking hardware cursor. */
void lcd_cursor_show(uint8_t col, uint8_t row);
/** Disable the hardware cursor. */
void lcd_cursor_hide(void);
/** Render the design window: above is row 0 and below is row 1 (a NULL
 *  row is blank). cursor_line selects the row holding the hardware
 *  cursor; cursor_on_box puts it on the BOX cell, otherwise on
 *  picks[cursor_index]. */
void lcd_show_design_rows(const LcdDesignRow *above,
			  const LcdDesignRow *below, uint8_t cursor_line,
			  bool cursor_on_box, uint8_t cursor_index);

/** Draw the boot banner and version lines, then hold them for 2 s. */
void lcd_show_boot(void);
/** Clear the panel, show one boot-time status line, hold it for 2 s. */
void lcd_show_boot_status(const char *msg);
/** Show one status line at the top and hold it for 2 s. */
void lcd_show_status_line(const char *msg);
/** Hide the cursor and show an operator input error message. */
void lcd_show_error(const char *msg);
#if !DROPBOX_LCD_16X2
/** Draw the static four-row operator menu; ota_available selects the
 *  third item text. The 16x2 panel uses the lcd_menu_select() popup. */
void lcd_show_menu(bool ota_available);
#endif
/** Draw the confirmation shown after a design is stored. */
void lcd_show_design_loaded(int blocks, int picks);
/** Draw the confirmation shown after program mode is cancelled. */
void lcd_show_design_cancelled(void);
/** Draw one two-block page of the active design; a NULL block is blank. */
void lcd_show_design_page(const PatternBlock *block1, int number1,
			  const PatternBlock *block2, int number2);
/** Draw the design error screen with a detail line. */
void lcd_show_design_error(const char *detail);
/** Draw one OTA or setup-portal screen. */
void lcd_show_ota_screen(LcdOtaScreen screen);
/** Draw the OTA confirmation result. */
void lcd_show_ota_result(bool confirmed);
/** Draw the notice shown when a design arrives from the web portal. */
void lcd_show_notice(bool saved);
/** Show a short popup: title on the first text row, detail below. */
void lcd_show_popup(const char *title, const char *detail);
#if DROPBOX_LCD_16X2
/** Run the 2-line scrolling popup menu and return the chosen 0-based
 *  index, -1 for back, or LCD_MENU_SERVICE. */
int lcd_menu_select(void);
#endif

void lcd_clear(void);
#else
/** No-op LCD scanner used when LCD support is disabled. */
inline void i2c_scan(void) {}
/** No-op LCD initializer used when LCD support is disabled. */
inline void lcd_init(void) {}
/** Ignore backlight requests when LCD support is disabled. */
inline void lcd_backlight_set(bool) {}
/** Ignore LCD text when LCD support is disabled. */
inline void lcd_print_line(uint8_t, const char *) {}
/** Ignore status rendering when LCD support is disabled. */
inline void lcd_show_status(int, bool) {}
/** Ignore jam rendering when LCD support is disabled. */
inline void lcd_show_jam(void) {}
/** Ignore firmware-updated rendering when LCD support is disabled. */
inline void lcd_show_firmware_updated(void) {}
/** Ignore cursor requests when LCD support is disabled. */
inline void lcd_cursor_show(uint8_t, uint8_t) {}
/** Ignore cursor requests when LCD support is disabled. */
inline void lcd_cursor_hide(void) {}
/** Ignore design-window rendering when LCD support is disabled. */
inline void lcd_show_design_rows(const LcdDesignRow *, const LcdDesignRow *,
				 uint8_t, bool, uint8_t) {}
/** Ignore the boot screen when LCD support is disabled. */
inline void lcd_show_boot(void) {}
/** Ignore boot status text when LCD support is disabled. */
inline void lcd_show_boot_status(const char *) {}
/** Ignore status text when LCD support is disabled. */
inline void lcd_show_status_line(const char *) {}
/** Ignore error text when LCD support is disabled. */
inline void lcd_show_error(const char *) {}
#if !DROPBOX_LCD_16X2
/** Ignore menu rendering when LCD support is disabled. */
inline void lcd_show_menu(bool) {}
#endif
/** Ignore design confirmation when LCD support is disabled. */
inline void lcd_show_design_loaded(int, int) {}
/** Ignore the cancel confirmation when LCD support is disabled. */
inline void lcd_show_design_cancelled(void) {}
/** Ignore design paging when LCD support is disabled. */
inline void lcd_show_design_page(const PatternBlock *, int,
				 const PatternBlock *, int) {}
/** Ignore design errors when LCD support is disabled. */
inline void lcd_show_design_error(const char *) {}
/** Ignore OTA screens when LCD support is disabled. */
inline void lcd_show_ota_screen(LcdOtaScreen) {}
/** Ignore the OTA result when LCD support is disabled. */
inline void lcd_show_ota_result(bool) {}
/** Ignore the portal notice when LCD support is disabled. */
inline void lcd_show_notice(bool) {}
/** Ignore popup requests when LCD support is disabled. */
inline void lcd_show_popup(const char *, const char *) {}
#if DROPBOX_LCD_16X2
/** Report "back" immediately when LCD support is disabled. */
inline int lcd_menu_select(void) { return -1; }
#endif
#endif

#ifdef __cplusplus
}
#endif
