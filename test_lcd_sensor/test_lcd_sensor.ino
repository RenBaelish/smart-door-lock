

#include <Wire.h>
#include <LiquidCrystal_I2C.h>

#define I2C_SDA_PIN       14
#define I2C_SCL_PIN       15

#define TRIG_PIN          13
#define ECHO_PIN          12

const float TARGET_DISTANCE_CM = 5.0;

LiquidCrystal_I2C* activeLcd = nullptr;
bool lcdReady = false;
uint8_t lcdAddress = 0x27;

String pad16(const String& text) {
  String res = text;
  if (res.length() > 16) {
    return res.substring(0, 16);
  }
  while (res.length() < 16) {
    res += " ";
  }
  return res;
}

void printLCD(const String& line1, const String& line2) {
  if (!lcdReady || activeLcd == nullptr) return;
  activeLcd->setCursor(0, 0);
  activeLcd->print(pad16(line1));
  activeLcd->setCursor(0, 1);
  activeLcd->print(pad16(line2));
}

bool initLCD() {
  Wire.end();
  pinMode(I2C_SDA_PIN, INPUT_PULLUP);
  pinMode(I2C_SCL_PIN, INPUT_PULLUP);
  Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN, 100000);

  uint8_t testAddrs[] = {0x27, 0x3F};
  for (uint8_t addr : testAddrs) {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() == 0) {
      lcdAddress = addr;
      lcdReady = true;

      if (activeLcd != nullptr) delete activeLcd;
      activeLcd = new LiquidCrystal_I2C(lcdAddress, 16, 2);

      activeLcd->init();

      Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN, 100000);
      activeLcd->begin(16, 2);
      activeLcd->backlight();

      Serial.printf("[LCD OK] LCD I2C ditemukan di alamat 0x%02X!\n", lcdAddress);
      printLCD("TEST SENSOR...", "MEMULAI SISTEM");
      delay(1200);
      return true;
    }
  }

  Serial.println("[LCD WARNING] LCD I2C belum terdeteksi. Cek SDA=IO14, SCL=IO15, 5V, dan GND.");
  return false;
}

float readDistanceCm() {

  pinMode(TRIG_PIN, OUTPUT);
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(4);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);

  pinMode(ECHO_PIN, INPUT);
  long duration = pulseIn(ECHO_PIN, HIGH, 30000);

  if (duration == 0 && ECHO_PIN != TRIG_PIN) {
    pinMode(TRIG_PIN, OUTPUT);
    digitalWrite(TRIG_PIN, LOW);
    delayMicroseconds(4);
    digitalWrite(TRIG_PIN, HIGH);
    delayMicroseconds(10);
    digitalWrite(TRIG_PIN, LOW);
    pinMode(TRIG_PIN, INPUT);
    duration = pulseIn(TRIG_PIN, HIGH, 30000);
    pinMode(TRIG_PIN, OUTPUT);
    digitalWrite(TRIG_PIN, LOW);
  }

  if (duration <= 0) {
    return 999.0;
  }

  float dist = (duration * 0.0343f) / 2.0f;

  if (dist < 0.4f) {
    return 999.0;
  }
  return dist;
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\n==================================================");
  Serial.println("  TEST HARDWARE: LCD I2C 16x2 + SENSOR HC-SR04   ");
  Serial.println("==================================================");

  initLCD();

  pinMode(TRIG_PIN, OUTPUT);
  digitalWrite(TRIG_PIN, LOW);
  if (ECHO_PIN != TRIG_PIN) {
    pinMode(ECHO_PIN, INPUT);
  }

  Serial.println("Sistem siap! Dekatkan tangan ke sensor untuk menguji jarak.");
}

void loop() {
  float distance = readDistanceCm();

  String baris1;
  String baris2;

  if (distance >= 999.0) {
    baris1 = "JARAK: --.- cm";
    baris2 = "TIDAK ADA OBJEK ";
    Serial.println("[SENSOR] Tidak ada pantulan objek (Jarak > 4m atau kabel belum pas)");
  } else {
    baris1 = "JARAK: " + String(distance, 1) + " cm";

    if (distance <= TARGET_DISTANCE_CM) {
      baris2 = "** OBJEK <=5CM **";
      Serial.printf("[DETEKSI <= 5CM!] Jarak: %.1f cm -> OBJEK TERDETEKSI!\n", distance);
    } else {
      baris2 = "STATUS: > 5 CM  ";
      Serial.printf("[SENSOR] Jarak: %.1f cm (Di luar target 5 cm)\n", distance);
    }
  }

  printLCD(baris1, baris2);

  delay(250);
}

