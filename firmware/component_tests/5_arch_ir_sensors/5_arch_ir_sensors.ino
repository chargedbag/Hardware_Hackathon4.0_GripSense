// GripSense component test 5: the four arch IR sensors
// IR1 and IR2 OUT each go through their own 10k to A2 (GPIO2). IR3 and IR4 OUT each through 10k to A3 (GPIO3).
// All sensors on 3V3, never 5 V. The RFID reader may stay connected.
// Board: Pcbcupid GLYPH C5. Serial Monitor: 115200. Motor 5 V supply: OFF.
const int TOP_PIN = 2, SIDE_PIN = 3;  // shared with the RFID reader's SCK and MOSI

int millivolts(int pin) {
  long sum = 0;
  for (int i = 0; i < 32; i++) sum += analogReadMilliVolts(pin);
  return sum / 32;
}
// Typical IR modules pull LOW when they see something. Expected at 3.3 V:
// none = about 3100 mV, one = about 1100 mV, both = below 300 mV.
int seen(int mv) { return mv > 2100 ? 0 : (mv > 600 ? 1 : 2); }

void setup() {
  pinMode(28, OUTPUT); digitalWrite(28, HIGH);  // keep the RFID reader deselected
  pinMode(TOP_PIN, INPUT); pinMode(SIDE_PIN, INPUT);
  Serial.begin(115200);
}

void loop() {
  int top = millivolts(TOP_PIN), side = millivolts(SIDE_PIN);
  Serial.printf("Top pair IR1+IR2: %4d mV, %d of 2 see something   Side pair IR3+IR4: %4d mV, %d of 2\n",
                top, seen(top), side, seen(side));
  delay(400);
}
// PASS: cover IR1, then IR2, then both. Each step must move the top value by more than 300 mV.
// Then do the same with IR3 and IR4 for the side value. Turn the module's screw to set the distance.
