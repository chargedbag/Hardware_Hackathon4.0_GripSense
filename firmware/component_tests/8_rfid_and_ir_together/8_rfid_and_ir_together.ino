// GripSense component test 8: RFID reader and arch IR sensors together on the shared pins
// Run this only after tests 4 and 5 pass on their own. Same wiring as both tests.
// Board: Pcbcupid GLYPH C5. Serial Monitor: 115200. Motor 5 V supply: OFF.
#include <SPI.h>
const int SCK_PIN = 2, MOSI_PIN = 3, MISO_PIN = 12, SS_PIN = 28;

void writeReg(byte reg, byte value) {
  SPI.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE0));
  digitalWrite(SS_PIN, LOW);
  SPI.transfer(reg << 1); SPI.transfer(value);
  digitalWrite(SS_PIN, HIGH);
  SPI.endTransaction();
}
byte readReg(byte reg) {
  SPI.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE0));
  digitalWrite(SS_PIN, LOW);
  SPI.transfer((reg << 1) | 0x80);
  byte value = SPI.transfer(0);
  digitalWrite(SS_PIN, HIGH);
  SPI.endTransaction();
  return value;
}
// Sends bytes to the tag and returns how many bytes came back (0 = no answer).
int talk(const byte *out, int count, int lastBits, byte *in, int space) {
  writeReg(0x01, 0x00); writeReg(0x04, 0x7F); writeReg(0x0A, 0x80);
  for (int i = 0; i < count; i++) writeReg(0x09, out[i]);
  writeReg(0x0D, lastBits); writeReg(0x01, 0x0C); writeReg(0x0D, 0x80 | lastBits);
  unsigned long start = millis();
  while (!(readReg(0x04) & 0x20)) if (millis() - start > 30) return 0;
  if (readReg(0x06) & 0x1B) return 0;
  int n = min((int)readReg(0x0A), space);
  for (int i = 0; i < n; i++) in[i] = readReg(0x09);
  return n;
}
// Starts SPI and the reader. Returns the chip version (0x00 or 0xFF = no reader).
byte startReader() {
  pinMode(SS_PIN, OUTPUT); digitalWrite(SS_PIN, HIGH);
  SPI.begin(SCK_PIN, MISO_PIN, MOSI_PIN, -1);
  writeReg(0x01, 0x0F); delay(50);  // soft reset
  writeReg(0x2A, 0x8D); writeReg(0x2B, 0x3E); writeReg(0x2C, 0); writeReg(0x2D, 30);
  writeReg(0x15, 0x40); writeReg(0x11, 0x3D);
  writeReg(0x14, readReg(0x14) | 0x03);  // antenna on
  delay(5);
  return readReg(0x37);
}
// Reads a 4-byte card number, or the first part of a longer one.
bool readCard(byte uid[5]) {
  byte wake = 0x52, answer[2], ask[2] = {0x93, 0x20};
  if (talk(&wake, 1, 7, answer, 2) != 2) return false;
  if (talk(ask, 2, 0, uid, 5) != 5) return false;
  return (uid[0] ^ uid[1] ^ uid[2] ^ uid[3]) == uid[4];
}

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
  pinMode(SS_PIN, OUTPUT); digitalWrite(SS_PIN, HIGH);
  Serial.begin(115200);
  delay(1500);
}

void loop() {
  // 1. Pins belong to the RFID reader.
  byte version = startReader(), uid[5];
  bool tag = readCard(uid);
  // 2. Release the pins, keep the reader deselected, and read the IR sensors.
  SPI.end();
  digitalWrite(SS_PIN, HIGH);
  pinMode(TOP_PIN, INPUT); pinMode(SIDE_PIN, INPUT);
  delay(5);
  int top = millivolts(TOP_PIN), side = millivolts(SIDE_PIN);

  Serial.printf("RFID 0x%02X ", version);
  if (version == 0x00 || version == 0xFF) Serial.print("NO READER        ");
  else if (tag) Serial.printf("tag %02X:%02X:%02X:%02X  ", uid[0], uid[1], uid[2], uid[3]);
  else Serial.print("no tag           ");
  Serial.printf("| top %4d mV (%d of 2)  side %4d mV (%d of 2)\n", top, seen(top), side, seen(side));
  delay(400);
}
// PASS: the tag number stays right while you cover the IR sensors, and the IR values match test 5.
