// GripSense component test 7: pad magnetometers (QMC), only if you fitted them
// Both SCL to D7 (GPIO7). Left SDA to MI (GPIO25). Right SDA to TX (GPIO11). Power from 3V3.
// Board: Pcbcupid GLYPH C5. Serial Monitor: 115200. Motor 5 V supply: OFF.
#include <Wire.h>

void scan(const char *name, int sda) {
  Wire.begin(sda, 7, 100000);
  int found = 0;
  for (int address = 8; address < 127; address++) {
    Wire.beginTransmission(address);
    if (Wire.endTransmission() != 0) continue;
    found++;
    Wire.beginTransmission(address);
    Wire.write(0x00);
    Wire.endTransmission(false);
    int id = Wire.requestFrom(address, 1) == 1 ? Wire.read() : -1;
    Serial.printf("%s pad: device at 0x%02X, register 0 = 0x%02X\n", name, address, id);
  }
  if (!found) Serial.printf("%s pad: nothing found\n", name);
  Wire.end();
}

void setup() {
  Serial.begin(115200);
  delay(1500);
}

void loop() {
  scan("Left", 25);
  scan("Right", 11);
  Serial.println();
  delay(2000);
}
// PASS: exactly one device on each side, at the same address.
