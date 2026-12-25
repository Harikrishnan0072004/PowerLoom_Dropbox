#pragma once

#ifndef DROPBOX_BOOTUP_BANNER
#define DROPBOX_BOOTUP_BANNER "Tilt Pvt Ltd v1"
#endif

static inline void boot_banner()
{   

 #if USE_LCD_16X2
 lcd16_center_line(0, DROPBOX_BOOTUP_BANNER);
  #else
  lcd_center_line(1, DROPBOX_BOOTUP_BANNER);
  #endif
delay(2000);
lcd_clear();
}