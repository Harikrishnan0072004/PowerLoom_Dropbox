#define SCL_PIN 14
#define SDO_PIN 38

uint16_t readKeys() {
  uint16_t v = 0;
  for (int i = 0; i < 16; i++) {
    digitalWrite(SCL_PIN, LOW);
    delayMicroseconds(10);
    if (!digitalRead(SDO_PIN)) v |= (1 << i);  // active low
    digitalWrite(SCL_PIN, HIGH);
    delayMicroseconds(10);
  }
  delay(2);  // let the chip finish the frame
  return v;
}

void setup() {
  Serial.begin(115200);
  pinMode(SCL_PIN, OUTPUT);
  digitalWrite(SCL_PIN, HIGH);
  pinMode(SDO_PIN, INPUT_PULLUP);
}

void loop() {
  static uint16_t last = 0;
  uint16_t k = readKeys();
  if (k != last) {
    last = k;
    Serial.printf("mask=0x%04X  keys:", k);
    for (int i = 0; i < 16; i++) if (k & (1 << i)) Serial.printf(" %d", i + 1);
    Serial.println();
  }
  delay(10);
}
