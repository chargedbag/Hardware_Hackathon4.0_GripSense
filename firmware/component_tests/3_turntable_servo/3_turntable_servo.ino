// GripSense component test 3: MG90S servo on J2 (signal GPIO1) and its current sense (GPIO6)
// J2: pin 1 brown, pin 2 red, pin 3 orange. Needs the motor 5 V supply.
// Board: Pcbcupid GLYPH C5. Serial Monitor: 115200. Take the arm off the horn first.
const int SERVO = 1, SENSE = 6;
const int COILS[] = {9, 8, 4, 5, 24, 23, 15, 10};
bool running = false;
int pulse = 1450;  // microseconds, the same centre as the GripSense firmware

void writePulse(int us) { ledcWrite(SERVO, (uint32_t)us * 16384UL / 20000UL); }

void moveTo(int target) {
  if (!running) {
    if (!ledcAttach(SERVO, 50, 14)) { Serial.println("PWM failed to start"); return; }
    pulse = 1450;
    writePulse(pulse);
    running = true;
    Serial.println("Servo on. It jumps to the centre first.");
    delay(1000);
  }
  int peak = 0;
  while (pulse != target) {
    pulse += constrain(target - pulse, -8, 8);
    writePulse(pulse);
    delay(20);
    peak = max(peak, (int)analogReadMilliVolts(SENSE));
  }
  Serial.printf("At %d us. Highest current-sense reading on the way: %d mV\n", pulse, peak);
}

void help() { Serial.println("\nc = centre   l = 45 degrees one way   r = 45 degrees the other way   x = servo off"); }

void setup() {
  for (int p : COILS) { pinMode(p, OUTPUT); digitalWrite(p, LOW); }
  Serial.begin(115200);
  delay(1500);
  help();
}

void loop() {
  if (!Serial.available()) { delay(5); return; }
  switch (tolower(Serial.read())) {
    case 'c': moveTo(1450); break;
    case 'l': moveTo(975); break;
    case 'r': moveTo(1925); break;
    case 'x': if (running) { ledcDetach(SERVO); running = false; } Serial.println("Servo off."); break;
    case '?': help(); break;
  }
}
// PASS: it moves smoothly both ways and returns to the centre without buzzing or resetting the GLYPH.
