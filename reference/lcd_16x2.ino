#include <LiquidCrystal.h>

#define LCD_RS 16
#define LCD_E  17
#define LCD_D4 10
#define LCD_D5 21
#define LCD_D6 14
#define LCD_D7 8

LiquidCrystal lcd(LCD_RS, LCD_E, LCD_D4, LCD_D5, LCD_D6, LCD_D7);

void setup() {
  lcd.begin(16, 2);
  lcd.setCursor(0, 0);
  lcd.print("Hello ESP32-S3");
  lcd.setCursor(0, 1);
  lcd.print("JHD162A OK");
}

void loop() {
  lcd.setCursor(11, 1);
  lcd.print(millis() / 1000);
  lcd.print("   ");
  delay(500);
}
