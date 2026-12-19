// GripSense component test 6: jaw IR sensor (IR5)
// OUT to D0 (GPIO0), VCC to 3V3, GND. GPIO0 also has the on-board LED, so this sketch never drives it.
// Board: Pcbcupid GLYPH C5. Serial Monitor: 115200. Motor 5 V supply: OFF.
const int JAW_IR = 0;
int last = -1;
unsigned long lastPrint = 0;

void setup() {
  pinMode(JAW_IR, INPUT);
  Serial.begin(115200);
}

void loop() {
  int level = digitalRead(JAW_IR);
  if (level != last || millis() - lastPrint > 2000) {
    Serial.printf("Jaw IR (GPIO0): %s\n", level ? "HIGH = nothing in front" : "LOW  = object in front");
    last = level; lastPrint = millis();
  }
  delay(20);
}
// PASS: it follows your hand every time, and the module's own LED agrees with the text.
// If it stays LOW while the module's LED is off, the on-board LED is loading the pin. Tell Claude.
