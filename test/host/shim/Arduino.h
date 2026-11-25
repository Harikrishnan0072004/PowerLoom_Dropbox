#ifndef DROPBOX_HOST_ARDUINO_SHIM_H
#define DROPBOX_HOST_ARDUINO_SHIM_H
/* Empty stand-in so PC tests can compile src/ modules whose header chain pulls
 * <Arduino.h> without needing it (dropbox_state.h -> keypad.h -> Arduino.h).
 * Only for host builds: nothing here provides pins, Serial or delay, so any
 * real hardware call stays a compile error, which is the point. */
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#endif
