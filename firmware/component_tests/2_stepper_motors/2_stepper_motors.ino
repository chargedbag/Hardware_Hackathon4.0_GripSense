// GripSense component test 2: both 28BYJ-48 steppers through the ULN2003 boards
// Lift M1: GPIO 9, 8, 4, 5.  Jaws M2: GPIO 24, 23, 15, 10.  (IN1, IN2, IN3, IN4)
// Board: Pcbcupid GLYPH C5. Serial Monitor: 115200.
// First run 'c' and watch the four LEDs on each ULN2003 board. Motors must turn freely.
const int COIL[2][4] = {{9, 8, 4, 5}, {24, 23, 15, 10}};
const char *NAME[2] = {"LIFT M1", "JAWS M2"};
const byte SEQUENCE[8] = {1, 3, 2, 6, 4, 12, 8, 9};  // half-step
const int MOVE_STEPS = 1019;                          // a quarter turn of the output shaft

void coils(int motor, byte mask) {
  for (int i = 0; i < 4; i++) digitalWrite(COIL[motor][i], (mask >> i) & 1);
}
void allOff() { coils(0, 0); coils(1, 0); }
bool stopPressed() { return Serial.available() && tolower(Serial.read()) == 'x'; }

void help() {
  Serial.println("\nc = light each ULN2003 LED in turn");
  Serial.println("1 = lift a quarter turn one way    2 = lift back");
  Serial.println("3 = jaws a quarter turn one way    4 = jaws back");
  Serial.println("x = stop at once");
}

void turn(int motor, int direction) {
  while (Serial.available()) Serial.read();
  Serial.printf("%s turning %s...\n", NAME[motor], direction > 0 ? "one way" : "back");
  int phase = 0;
  for (int i = 0; i < MOVE_STEPS; i++) {
    phase = (phase + (direction > 0 ? 1 : 7)) % 8;
    coils(motor, SEQUENCE[phase]);
    delay(2);
    if (stopPressed()) { Serial.println("Stopped."); break; }
  }
  allOff();
  Serial.println("Done, coils off.");
}

void walk() {
  while (Serial.available()) Serial.read();
  for (int m = 0; m < 2; m++)
    for (int i = 0; i < 4; i++) {
      Serial.printf("%s IN%d (GPIO%d)\n", NAME[m], i + 1, COIL[m][i]);
      coils(m, 1 << i);
      delay(700);
      allOff();
      if (stopPressed()) { Serial.println("Stopped."); return; }
    }
  Serial.println("Done, coils off.");
}

void setup() {
  for (auto &motor : COIL) for (int p : motor) { pinMode(p, OUTPUT); digitalWrite(p, LOW); }
  Serial.begin(115200);
  delay(1500);
  help();
}

void loop() {
  if (!Serial.available()) { delay(5); return; }
  switch (tolower(Serial.read())) {
    case 'c': walk(); break;
    case '1': turn(0, 1); break;
    case '2': turn(0, -1); break;
    case '3': turn(1, 1); break;
    case '4': turn(1, -1); break;
    case 'x': allOff(); Serial.println("Coils off."); break;
    case '?': help(); break;
  }
}
// PASS: the LEDs light in the order IN1 to IN4, and each motor turns a quarter turn and back.
