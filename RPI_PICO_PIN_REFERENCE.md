# Raspberry Pi Pico Pin Reference

This table maps the firmware pin macros to Raspberry Pi Pico GPIO names and physical board pins.
Arduino GPIO numbers and Pico `GPxx` numbers are the same for this project.

| Firmware macro / array | GPIO | Pico label | Physical pin | Function |
|---|---:|---|---:|---|
| `I2C_SDA` | 6 | GP6 | 9 | I2C1 SDA |
| `I2C_SCL` | 7 | GP7 | 10 | I2C1 SCL |
| `KP_ROW_4_PIN` | 8 | GP8 | 11 | Keypad row 4 |
| `KP_ROW_3_PIN` | 9 | GP9 | 12 | Keypad row 3 |
| `KP_COL_4_PIN` | 10 | GP10 | 14 | Keypad column 4 |
| `KP_ROW_2_PIN` | 11 | GP11 | 15 | Keypad row 2 |
| `KP_COL_3_PIN` | 12 | GP12 | 16 | Keypad column 3 |
| `KP_ROW_1_PIN` | 13 | GP13 | 17 | Keypad row 1 |
| `COIL_A` | 14 | GP14 | 19 | Actuator coil A |
| `COIL_B` | 15 | GP15 | 20 | Actuator coil B |
| `COIL_CONTROL_SENSOR` | 18 | GP18 | 24 | Coil/encoder control sensor |
| `BREAK_SENSOR` | 19 | GP19 | 25 | Break sensor |
| `KP_COL_1_PIN` | 20 | GP20 | 26 | Keypad column 1 |
| `KP_COL_2_PIN` | 21 | GP21 | 27 | Keypad column 2 |
| `BCD_PIN_A` | 22 | GP22 | 29 | BCD display bit A (LSB) |
| `HB_LED` | 25 | GP25 | -- | Pico onboard LED |
| `BCD_PIN_B` | 26 | GP26 | 31 | BCD display bit B |
| `BCD_PIN_C` | 27 | GP27 | 32 | BCD display bit C |
| `BCD_PIN_D` | 28 | GP28 | 34 | BCD display bit D (MSB) |

## Keypad arrays

- `kp_row_pins[]`: GP13, GP11, GP9, GP8
- `kp_col_pins[]`: GP20, GP21, GP12, GP10

## BCD array

- `bcd_pins[]`: GP22, GP26, GP27, GP28

## I2C configuration

- Bus: `Wire1`
- SDA: GP6
- SCL: GP7
- LCD address: `0x27`
- RTC address: `0x68`
- EEPROM address: `0x50`

## Unused Pins

The following Raspberry Pi Pico GPIO pins (GP0 through GP28) are currently unassigned and available for future expansion:
- **GP0, GP1, GP2, GP3, GP4, GP5**
- **GP16, GP17**
- **GP23, GP24**

## Notes

- GPIO numbers are the values passed to Arduino functions such as `pinMode()`, `digitalRead()`, and `digitalWrite()`.
- Physical pin numbers are included for wiring reference and may differ for Pico W or Pico variants.
- `LED_BUILTIN` is used for `HB_LED` and represents the onboard LED on GP25.
