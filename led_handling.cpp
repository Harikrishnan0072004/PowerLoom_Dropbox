#include "led_handling.h"

#if DROPBOX_FEATURE_HEARTBEAT
namespace {
uint32_t hb_last = 0;
}

void hb_pattern(uint16_t on_ms, uint16_t off_ms) {
  uint32_t now = millis();
  bool lit = digitalRead(HB_LED);
  uint32_t want = lit ? on_ms : off_ms;
  if ((uint32_t)(now - hb_last) >= want) {
    hb_last = now;
    digitalWrite(HB_LED, !lit);
  }
}

void hb_blink(int times, int ms) {
  for (int i = 0; i < times; i++) {
    digitalWrite(HB_LED, HIGH); delay(ms);
    digitalWrite(HB_LED, LOW);  delay(ms);
  }
}
#endif

#if DROPBOX_FEATURE_BCD_DISPLAY
void bcd_init() {
  for (int i = 0; i < 4; i++) pinMode(BCD_PINS[i], OUTPUT);
  for (int i = 0; i < 4; i++) {
    digitalWrite(BCD_PINS[i], (BCD_BLANK >> i) & 1);
  }
}

void display_box_number(int box) {
  const int code = (box >= 0 && box <= 9) ? box : BCD_BLANK;
  for (int i = 0; i < 4; i++) {
    digitalWrite(BCD_PINS[i], (code >> i) & 1);
  }
}
#endif

#if DROPBOX_FEATURE_COILS
namespace {
bool coil_a_energized = false;
bool coil_b_energized = false;
}

void coil_pulse(uint8_t pin) {
  digitalWrite(pin, HIGH);
}

void coil_release(uint8_t pin) {
  digitalWrite(pin, LOW);
}

void coil_release_active() {
  if (coil_a_energized) coil_release(LED_A);
  if (coil_b_energized) coil_release(LED_B);
  coil_a_energized = false;
  coil_b_energized = false;
}

void coil_apply_transition(int from_box, int to_box) {
  const int current_box = from_box < to_box ? from_box : to_box;
  const int next_box = from_box < to_box ? to_box : from_box;
  bool pulse_a = false;
  bool pulse_b = false;

  if (current_box == BOX_1 && next_box == BOX_2) {
    pulse_a = true;
  } else if (current_box == BOX_2 && next_box == BOX_3) {
    pulse_a = true;
    pulse_b = true;
  } else if (current_box == BOX_3 && next_box == BOX_4) {
    pulse_b = true;
  }

  if (!pulse_a && coil_a_energized) coil_release(LED_A);
  if (!pulse_b && coil_b_energized) coil_release(LED_B);
  if (pulse_a) coil_pulse(LED_A);
  if (pulse_b) coil_pulse(LED_B);
  coil_a_energized = pulse_a;
  coil_b_energized = pulse_b;
}
#endif
