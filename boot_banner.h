#ifndef BOOT_BANNER_H
#define BOOT_BANNER_H

#pragma once

#ifndef DROPBOX_BOOTUP_BANNER
#define DROPBOX_BOOTUP_BANNER "TilT Pvt Ltd"
#endif

inline void boot_banner()
{
#if USE_LCD_16X2
	lcd16_center_line(0, DROPBOX_BOOTUP_BANNER);
#else
	lcd_center_line(1, DROPBOX_BOOTUP_BANNER);
#endif
	delay(2000);
	lcd_clear();
}

#endif // BOOT_BANNER_H