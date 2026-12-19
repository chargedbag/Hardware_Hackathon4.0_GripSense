// GripSense component test 1: limit switches (Rev D PCB, J3 = lift, J4 = jaws)
// Wiring: switch COM to pin 3 (GND), switch NC to pin 2 (signal). Pin 1 stays empty.
// Board: Pcbcupid GLYPH C5. Serial Monitor: 115200. Motor 5 V supply: OFF.
const int LIFT_LIMIT = 26, JAW_LIMIT = 27;
const int COILS[] = {9, 8, 4, 5, 24, 23, 15, 10};
int lastLift = -1, lastJaw = -1;
unsigned long lastPrint = 0;

const char *text(int level) { return level ? "HIGH = pressed, or wire open" : "LOW  = free"; }

void setup() {
  for (int p : COILS) { pinMode(p, OUTPUT); digitalWrite(p, LOW); }
  pinMode(LIFT_LIMIT, INPUT);  // the PCB has 10k pull-ups (R2, R3)
  pinMode(JAW_LIMIT, INPUT);
  Serial.begin(115200);
}

void loop() {
  int lift = digitalRead(LIFT_LIMIT), jaw = digitalRead(JAW_LIMIT);
  if (lift != lastLift || jaw != lastJaw || millis() - lastPrint > 2000) {
    Serial.printf("Lift J3 (GPIO26): %-30s  Jaw J4 (GPIO27): %s\n", text(lift), text(jaw));
    lastLift = lift; lastJaw = jaw; lastPrint = millis();
  }
  delay(20);
}
// PASS: LOW when free, HIGH when pressed, HIGH when you pull the plug out.
