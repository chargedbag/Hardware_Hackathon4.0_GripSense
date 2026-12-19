/* GripSense lift and jaw control for the Pcbcupid GLYPH C5 (ESP32-C5).
   Arduino IDE: board "Pcbcupid GLYPH C5", USB CDC On Boot = Enabled,
   Serial Monitor 115200 baud, any line ending.

   s = enable movement (nothing moves)    x = stop at once and disable
   u / d = lift up / down                 l / r = jaws close / open
   t = lift driver check: lights IN1..IN4 one by one on the M1 board
   ? = help

   WARNING: the limit switches are only shown, they do NOT stop the motors.
   Keep the lift and jaws away from their ends. */

// Motor pins, IN1..IN4 of each ULN2003 board
const uint8_t PINS[2][4] = { { 9, 8, 4, 5 },        // M1 lift
                             { 24, 23, 15, 10 } };  // M2 jaws
const uint8_t SERVO_PIN = 1, RFID_SS_PIN = 28;
const uint8_t LIFT_SWITCH = 26, JAW_SWITCH = 27;    // LOW = free, HIGH = pressed or wire open

// Change these to move further or at another speed
const uint32_t LIFT_STEPS = 450;      // about 5 mm (90.1 half-steps per mm, calculated)
const uint32_t JAW_STEPS = 180;       // about 5 mm of gap (36.0 half-steps per mm, calculated)
const uint32_t STEP_US[2] = { 3000, 3000 };
// If a direction is reversed, change false to true
const bool INVERT[2] = { false, false };

const uint8_t SEQUENCE[8] = { 1, 3, 2, 6, 4, 12, 8, 9 };  // half-step, bit 0 = IN1

bool enabled = false;
uint8_t phase[2] = { 0, 0 };
int motor = -1;            // -1 idle, 0 lift, 1 jaws
int direction = 1;
uint32_t stepsLeft = 0, lastStepUs = 0;
int testCoil = -1;         // -1 = not testing
uint32_t testMs = 0;

void writeCoils(int m, uint8_t bits) {
  for (int i = 0; i < 4; i++) digitalWrite(PINS[m][i], (bits >> i) & 1);
}

void allOff() {
  writeCoils(0, 0);
  writeCoils(1, 0);
  motor = -1;
  stepsLeft = 0;
  testCoil = -1;
}

void printSwitches() {
  Serial.printf("switches: lift=%s jaw=%s\n",
                digitalRead(LIFT_SWITCH) ? "PRESSED/OPEN WIRE" : "free",
                digitalRead(JAW_SWITCH) ? "PRESSED/OPEN WIRE" : "free");
}

void help() {
  Serial.println("s=enable  u=lift up  d=lift down  l=jaws close  r=jaws open  x=stop  t=lift driver check  ?=help");
  Serial.println("Limit switches do NOT stop the motors.");
  printSwitches();
}

void startMove(int m, int dir, const char *name) {
  motor = m;
  direction = INVERT[m] ? -dir : dir;
  stepsLeft = m == 0 ? LIFT_STEPS : JAW_STEPS;
  lastStepUs = micros();
  Serial.printf("MOVING %s\n", name);
}

void startTest() {
  testCoil = 0;
  testMs = millis();
  writeCoils(0, 1);
  Serial.println("M1 IN1 on");
}

void handle(char c) {
  if (c == '\r' || c == '\n' || c == ' ') return;
  if (c == 'x') {
    allOff();
    enabled = false;
    Serial.println("STOPPED. Press s to enable.");
    return;
  }
  if (c == '?') { help(); return; }
  if (motor >= 0 || testCoil >= 0) { Serial.println("BUSY, key ignored. x stops."); return; }
  if (c == 's') { enabled = true; Serial.println("ENABLED. Nothing moves yet."); return; }
  if (c != 'u' && c != 'd' && c != 'l' && c != 'r' && c != 't') { Serial.println("Unknown key."); help(); return; }
  if (!enabled) { Serial.println("Press s first."); return; }
  switch (c) {
    case 'u': startMove(0, 1, "lift up"); break;
    case 'd': startMove(0, -1, "lift down"); break;
    case 'l': startMove(1, -1, "jaws close"); break;
    case 'r': startMove(1, 1, "jaws open"); break;
    case 't': startTest(); break;
  }
}

void setup() {
  for (int m = 0; m < 2; m++)
    for (int i = 0; i < 4; i++) {
      pinMode(PINS[m][i], OUTPUT);
      digitalWrite(PINS[m][i], LOW);
    }
  pinMode(SERVO_PIN, OUTPUT);
  digitalWrite(SERVO_PIN, LOW);      // no servo pulses
  digitalWrite(RFID_SS_PIN, HIGH);
  pinMode(RFID_SS_PIN, OUTPUT);
  digitalWrite(RFID_SS_PIN, HIGH);   // RFID reader not selected
  pinMode(LIFT_SWITCH, INPUT);       // the PCB has 10k pull-ups
  pinMode(JAW_SWITCH, INPUT);
  Serial.begin(115200);
  delay(1500);
  Serial.println("\nGripSense lift and jaw control ready.");
  help();
}

void loop() {
  while (Serial.available()) handle((char)Serial.read());

  if (motor >= 0 && micros() - lastStepUs >= STEP_US[motor]) {
    lastStepUs = micros();
    phase[motor] = (phase[motor] + (direction > 0 ? 1 : 7)) % 8;
    writeCoils(motor, SEQUENCE[phase[motor]]);
    if (--stepsLeft == 0) {
      allOff();
      Serial.println("DONE, coils off.");
      printSwitches();
    }
  }

  if (testCoil >= 0 && millis() - testMs >= 1000) {
    testMs = millis();
    if (++testCoil >= 4) {
      allOff();
      Serial.println("Check finished. Did all 4 LEDs on M1 light up, one after another?");
    } else {
      writeCoils(0, 1 << testCoil);
      Serial.printf("M1 IN%d on\n", testCoil + 1);
    }
  }
}
