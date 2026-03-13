// ============================================================
// PCB BRING-UP / SENSOR TEST FILE
// ============================================================
//
// BOARD OVERVIEW
// ------------------------------------------------------------
// This PCB uses an ESP32-S3 (Waveshare S3 module) as the main MCU.
// The board includes:
//
// 1. Accelerometer: LIS2HH12
// 2. Three color sensors: TCS34727FN
// 3. I2C switch / multiplexer: TCA9548A
// 4. LCD display controller: GC9A01A
// 5. Touch controller: CST816S
// 6. Three white LEDs
// 7. Battery + USB-C power path
//
// The purpose of this file is to help with board bring-up and
// hardware validation by testing:
// - MCU boot / serial output
// - LED GPIOs
// - I2C bus
// - I2C multiplexer
// - Accelerometer
// - Color sensors
// - Touch controller
// - LCD display (if added)
//
// ============================================================
// IMPORTANT ARCHITECTURE
// ============================================================
//
// MAIN SENSOR BUS
// ------------------------------------------------------------
// The sensors are connected through a TCA9548A I2C multiplexer.
// The ESP32 talks to the TCA9548A on the main I2C bus.
//
// Main I2C pins:
// SDA = GPIO 3
// SCL = GPIO 46
//
// Arduino init used:
// Wire.begin(3, 46);
//
// TCA9548A I2C address:
// 0x70
//
// NOTE:
// The multiplexer is required because multiple downstream devices
// may have overlapping I2C addresses, so devices are isolated by
// channel selection.
//
// ============================================================
// CONFIRMED COMPONENTS
// ============================================================
//
// Accelerometer:
// LIS2HH12
// Typical I2C address: 0x1D or 0x1E depending on strap/config
// WHO_AM_I expected value: 0x41
//
// Color sensors (3 total):
// TCS34727FN
// Typical I2C address: 0x29
//
// I2C multiplexer:
// TCA9548A
// Address: 0x70
//
// LCD display:
// GC9A01A
// Uses SPI
//
// Touch controller:
// CST816S
// Uses I2C
//
// ============================================================
// GPIO PIN MAP
// ============================================================
//
// LEDs
// ------------------------------------------------------------
// LED1_IO = GPIO 1
// LED2_IO = GPIO 2
// LED3_IO = GPIO 42
//
// NOTE:
// GPIO42 is also shared with DISP_TP_RST (touch reset) based on
// the schematic seen earlier.
// That means using LED3 may also affect the touchscreen reset.
// Be careful if LED3 and touch reset are both actively used.
//
// Accelerometer
// ------------------------------------------------------------
// ACCEL_INT = GPIO 9
//
// Main I2C bus for sensors
// ------------------------------------------------------------
// SDA = GPIO 3
// SCL = GPIO 46
//
// USB
// ------------------------------------------------------------
// USB D- = GPIO 19
// USB D+ = GPIO 20
//
// LCD SPI interface
// ------------------------------------------------------------
// DISP_LCD_CS = GPIO 14
// DISP_MOSI = GPIO 10
// DISP_SCLK = GPIO 11
// DISP_MISO = GPIO 13
// DISP_LCD_DC = GPIO 35
// DISP_LCD_RST = GPIO 36
// DISP_LCD_BL = GPIO 37
//
// Touch controller
// ------------------------------------------------------------
// DISP_TP_SDA = GPIO 39
// DISP_TP_SCL = GPIO 40
// DISP_TP_INT = GPIO 41
// DISP_TP_RST = GPIO 42
//
// ============================================================
// LCD / ESP32-S3 WARNING
// ============================================================
//
// GPIO35 / GPIO36 / GPIO37 are used for LCD control signals:
// GPIO35 -> LCD DC
// GPIO36 -> LCD RST
// GPIO37 -> LCD BL
//
// There is a known concern that on some ESP32-S3 module variants,
// especially with octal flash / octal PSRAM, these pins may cause
// issues or have restrictions.
//
// Observed symptom from prior testing:
// - LCD flickering
//
// Therefore, if LCD behavior is unstable, do NOT assume it is
// purely a software issue. It may be related to hardware pin
// selection on this board revision.
//
// ============================================================
// EXPECTED I2C TOPOLOGY
// ============================================================
//
// The likely intended TCA9548A channel layout is:
//
// CH0 -> LIS2HH12 accelerometer
// CH1 -> Color sensor 1
// CH2 -> Color sensor 2
// CH3 -> Color sensor 3
// CH4 -> Touch controller (to be confirmed if needed)
//
// The accelerometer test code already assumes:
// accelerometer channel = 0
//
// The color sensor test code already assumes:
// sensor1 = channel 1
// sensor2 = channel 2
// sensor3 = channel 3
//
// IMPORTANT:
// If any test fails, verify the mux channel assignment before
// assuming the sensor or code is wrong.

#include <Wire.h>

// ============================================================
// SENSOR TEST CONSTANTS
// ============================================================

#define LED1 1
#define LED2 2
#define LED3 42

// I2C addresses
#define TCA9548A_ADDR    0x70
#define LIS2HH12_ADDR    0x1D
#define LIS2HH12_ADDR_ALT 0x1E
#define TCS34727_ADDR    0x29

// LIS2HH12 registers
#define LIS2HH12_WHO_AM_I  0x0F
#define LIS2HH12_CTRL1     0x20
#define LIS2HH12_OUT_X_L   0x28
#define LIS2HH12_WHO_AM_I_VAL 0x41

// TCS34727 registers (command bit = 0x80, auto-increment = 0x20)
#define TCS34727_ENABLE   0x00
#define TCS34727_ATIME    0x01
#define TCS34727_ID       0x12
#define TCS34727_CDATAL   0x14
#define TCS34727_RDATAL   0x16
#define TCS34727_GDATAL   0x18
#define TCS34727_BDATAL   0x1A
#define TCS34727_CMD      0x80
#define TCS34727_CMD_AUTO 0xA0

// Optional: set to 1 for continuous sensor monitoring every 5s
#define RUN_CONTINUOUS 0

// Optional: set to 1 to run flip detection in loop (board right-side up vs upside down)
#define RUN_FLIP_DETECT 1

// Stores accel I2C address after testLIS2HH12 succeeds (0x1D or 0x1E)
uint8_t g_accelAddr = LIS2HH12_ADDR;

// ----------------------------------------------------------------------------
void tcaSelect(uint8_t channel) {
  Wire.beginTransmission(TCA9548A_ADDR);
  Wire.write(1 << channel);
  Wire.endTransmission();
}

// ----------------------------------------------------------------------------
bool testTCA9548A() {
  Serial.println("\n--- TCA9548A Multiplexer Test ---");
  // Check mux responds on main bus
  Wire.beginTransmission(TCA9548A_ADDR);
  uint8_t err = Wire.endTransmission();
  if (err != 0) {
    Serial.println("TCA9548A: FAIL (no response at 0x70)");
    return false;
  }
  // Select each channel and ensure no bus error
  for (uint8_t ch = 0; ch < 4; ch++) {
    tcaSelect(ch);
    // Mux doesn't respond after select; we just verify no NACK on write
    if (Wire.getWriteError()) {
      Serial.printf("TCA9548A: FAIL (channel %d)\n", ch);
      return false;
    }
  }
  Serial.println("TCA9548A: OK");
  return true;
}

// ----------------------------------------------------------------------------
bool testLIS2HH12() {
  Serial.println("\n--- LIS2HH12 Accelerometer Test ---");
  tcaSelect(0);

  uint8_t accelAddr = LIS2HH12_ADDR;
  Wire.beginTransmission(accelAddr);
  Wire.write(LIS2HH12_WHO_AM_I);
  if (Wire.endTransmission() != 0) {
    accelAddr = LIS2HH12_ADDR_ALT;
    Wire.beginTransmission(accelAddr);
    Wire.write(LIS2HH12_WHO_AM_I);
    if (Wire.endTransmission() != 0) {
      Serial.println("ACCEL: FAIL (no device at 0x1D or 0x1E)");
      return false;
    }
  }

  Wire.requestFrom(accelAddr, (uint8_t)1);
  if (Wire.available() < 1) {
    Serial.println("ACCEL: FAIL (no WHO_AM_I read)");
    return false;
  }
  uint8_t who = Wire.read();
  if (who != LIS2HH12_WHO_AM_I_VAL) {
    Serial.printf("ACCEL: FAIL (WHO_AM_I=0x%02X, expect 0x41)\n", who);
    return false;
  }
  g_accelAddr = accelAddr;
  Serial.printf("  WHO_AM_I = 0x%02X OK\n", who);

  // Enable accel: ODR 50Hz, axes on. CTRL1 = 0x47 (ODR 50Hz | HR | XYZ enable)
  Wire.beginTransmission(accelAddr);
  Wire.write(LIS2HH12_CTRL1);
  Wire.write(0x47);
  if (Wire.endTransmission() != 0) {
    Serial.println("ACCEL: FAIL (CTRL1 write)");
    return false;
  }
  delay(25);

  // Read OUT_X_L through OUT_Z_H (6 bytes, auto-increment)
  Wire.beginTransmission(accelAddr);
  Wire.write(LIS2HH12_OUT_X_L | 0x80);  // auto-increment
  if (Wire.endTransmission() != 0) {
    Serial.println("ACCEL: FAIL (read setup)");
    return false;
  }
  Wire.requestFrom(accelAddr, (uint8_t)6);
  if (Wire.available() < 6) {
    Serial.println("ACCEL: FAIL (read data)");
    return false;
  }
  int16_t x = (int16_t)(Wire.read() | (Wire.read() << 8));
  int16_t y = (int16_t)(Wire.read() | (Wire.read() << 8));
  int16_t z = (int16_t)(Wire.read() | (Wire.read() << 8));

  // ~0.061 mg/LSB at +/- 2g full scale (16-bit)
  float mgx = x * 0.061f;
  float mgy = y * 0.061f;
  float mgz = z * 0.061f;
  Serial.printf("  X=%d Y=%d Z=%d (raw)\n", x, y, z);
  Serial.printf("  X=%.1f Y=%.1f Z=%.1f mg\n", mgx, mgy, mgz);
  Serial.println("ACCEL: OK");
  return true;
}

// ----------------------------------------------------------------------------
bool testTCS34727(uint8_t channel, const char* label) {
  Serial.printf("\n--- TCS34727 Color Sensor %s (CH%d) ---\n", label, channel);
  tcaSelect(channel);

  Wire.beginTransmission(TCS34727_ADDR);
  Wire.write(TCS34727_CMD | TCS34727_ID);
  if (Wire.endTransmission() != 0) {
    Serial.printf("Color%s: FAIL (no device)\n", label);
    return false;
  }
  Wire.requestFrom(TCS34727_ADDR, (uint8_t)1);
  if (Wire.available() < 1) {
    Serial.printf("Color%s: FAIL (no ID read)\n", label);
    return false;
  }
  uint8_t id = Wire.read();
  // 0x44 = TCS34725, 0x4D = TCS34727, 0x10 = some TCS3472x variants
  if (id != 0x44 && id != 0x4D && id != 0x10) {
    Serial.printf("Color%s: FAIL (ID=0x%02X, expect 0x44/0x4D/0x10)\n", label, id);
    return false;
  }
  Serial.printf("  ID = 0x%02X OK\n", id);

  Wire.beginTransmission(TCS34727_ADDR);
  Wire.write(TCS34727_CMD | TCS34727_ENABLE);
  Wire.write(0x03);  // PON | AEN
  if (Wire.endTransmission() != 0) {
    Serial.printf("Color%s: FAIL (Enable write)\n", label);
    return false;
  }
  Wire.beginTransmission(TCS34727_ADDR);
  Wire.write(TCS34727_CMD | TCS34727_ATIME);
  Wire.write(0xFF);  // 256 cycles
  if (Wire.endTransmission() != 0) {
    Serial.printf("Color%s: FAIL (ATIME write)\n", label);
    return false;
  }
  delay(60);

  Wire.beginTransmission(TCS34727_ADDR);
  Wire.write(TCS34727_CMD_AUTO | TCS34727_CDATAL);
  if (Wire.endTransmission() != 0) {
    Serial.printf("Color%s: FAIL (read setup)\n", label);
    return false;
  }
  Wire.requestFrom(TCS34727_ADDR, (uint8_t)8);
  if (Wire.available() < 8) {
    Serial.printf("Color%s: FAIL (read data)\n", label);
    return false;
  }
  uint16_t c = Wire.read() | (Wire.read() << 8);
  uint16_t r = Wire.read() | (Wire.read() << 8);
  uint16_t g = Wire.read() | (Wire.read() << 8);
  uint16_t b = Wire.read() | (Wire.read() << 8);

  Serial.printf("  R=%u G=%u B=%u C=%u\n", r, g, b, c);
  Serial.printf("Color%s: OK\n", label);
  return true;
}

// ----------------------------------------------------------------------------
void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\n========================================");
  Serial.println("PCB BRING-UP / SENSOR TEST");
  Serial.println("========================================");

  pinMode(LED1, OUTPUT);
  pinMode(LED2, OUTPUT);
  pinMode(LED3, OUTPUT);

  Serial.println("\n--- LED Test ---");
  digitalWrite(LED1, HIGH);
  delay(500);
  digitalWrite(LED1, LOW);

  digitalWrite(LED2, HIGH);
  delay(500);
  digitalWrite(LED2, LOW);

  digitalWrite(LED3, HIGH);
  delay(500);
  digitalWrite(LED3, LOW);

  Serial.println("LED TEST COMPLETE");

  Wire.begin(3, 46);

  testTCA9548A();
  testLIS2HH12();
  testTCS34727(1, "1");
  testTCS34727(2, "2");
  testTCS34727(3, "3");

  Serial.println("\n========================================");
  Serial.println("=== ALL SENSOR TESTS COMPLETE ===");
  Serial.println("========================================\n");
}

void loop() {
#if RUN_CONTINUOUS
  delay(5000);
  Serial.println("\n--- Re-running sensor tests ---");
  testTCA9548A();
  testLIS2HH12();
  testTCS34727(1, "1");
  testTCS34727(2, "2");
  testTCS34727(3, "3");
#endif

#if RUN_FLIP_DETECT
  static bool lastUpsideDown = false;
  tcaSelect(0);
  Wire.beginTransmission(g_accelAddr);
  Wire.write(LIS2HH12_OUT_X_L | 0x80);
  if (Wire.endTransmission() == 0) {
    Wire.requestFrom(g_accelAddr, (uint8_t)6);
    if (Wire.available() >= 6) {
      int16_t x = (int16_t)(Wire.read() | (Wire.read() << 8));
      int16_t y = (int16_t)(Wire.read() | (Wire.read() << 8));
      int16_t z = (int16_t)(Wire.read() | (Wire.read() << 8));
      // Z points up when board is right-side up; down when flipped (axis depends on mounting)
      // If Z is negative, board is upside down (gravity pulling opposite)
      bool upsideDown = (z < -500);  // threshold ~30mg to avoid noise
      if (upsideDown != lastUpsideDown) {
        lastUpsideDown = upsideDown;
        Serial.println(upsideDown ? ">>> FLIPPED (Upside down)" : ">>> Right-side up");
      }
    }
  }
  delay(100);
#endif
}