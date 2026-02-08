#include <Arduino.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <math.h>

// --- Hardware Settings ---
#define TdsSensorPin 33
#define VREF 3.3f         // ESP32 ADC reference voltage is 3.3V
#define ADC_RES 4096.0f   // ESP32 has 12-bit ADC (0-4095)

// --- Timing ---
#define SAMPLE_INTERVAL_MS 40    // sample every 40 ms
#define DISPLAY_INTERVAL_MS 800  // update display every 800 ms

// --- Filtering Settings ---
#define SCOUNT 30        // number of samples for median filter
int analogBuffer[SCOUNT];
int analogBufferTemp[SCOUNT];
int analogBufferIndex = 0;
int copyIndex = 0;

// --- Calculation Variables ---
float averageVoltage = 0.0f;
float tdsValue = 0.0f;
float temperature = 25.0f;   // default temperature for compensation

// --- LCD Setup (Address 0x27 is common, if not try 0x3F) ---
LiquidCrystal_I2C lcd(0x27, 16, 2);

// Function Prototype
int getMedianNum(int bArray[], int iFilterLen);

void setup() {
  Serial.begin(115200);

  // ADC attenuation (allow reading up to ~3.3V)
  analogSetPinAttenuation(TdsSensorPin, ADC_11db);

  // Optional: set pinMode (not strictly necessary for ADC on ESP32)
  pinMode(TdsSensorPin, INPUT);

  // Initialize I2C and LCD
  Wire.begin();
  lcd.init();
  lcd.backlight();
  lcd.setCursor(0, 0);
  lcd.print("TDS Sensor Init");
  lcd.setCursor(0, 1);
  lcd.print("Please wait...");
  delay(1000);
  lcd.clear();

  // Initialize buffer
  for (int i = 0; i < SCOUNT; i++) {
    analogBuffer[i] = 0;
  }
}

void loop() {
  static unsigned long analogSampleTimepoint = 0UL;
  static unsigned long printTimepoint = 0UL;

  // 1) Sample ADC every SAMPLE_INTERVAL_MS
  if (millis() - analogSampleTimepoint >= SAMPLE_INTERVAL_MS) {
    analogSampleTimepoint = millis();
    analogBuffer[analogBufferIndex] = analogRead(TdsSensorPin);
    analogBufferIndex++;
    if (analogBufferIndex >= SCOUNT) analogBufferIndex = 0;
  }

  // 2) Process & display every DISPLAY_INTERVAL_MS
  if (millis() - printTimepoint >= DISPLAY_INTERVAL_MS) {
    printTimepoint = millis();

    // copy buffer for processing
    for (copyIndex = 0; copyIndex < SCOUNT; copyIndex++) {
      analogBufferTemp[copyIndex] = analogBuffer[copyIndex];
    }

    // median -> voltage
    averageVoltage = (float)getMedianNum(analogBufferTemp, SCOUNT) * VREF / ADC_RES;

    // temperature compensation
    float compensationCoefficient = 1.0f + 0.02f * (temperature - 25.0f);
    float compensationVoltage = averageVoltage / compensationCoefficient;

    // TDS calculation (empirical polynomial)
    tdsValue = (133.42f * pow(compensationVoltage, 3)
              - 255.86f * pow(compensationVoltage, 2)
              + 857.39f * compensationVoltage) * 0.5f;

    // Serial output
    Serial.print("Voltage: ");
    Serial.print(averageVoltage, 3);
    Serial.print(" V | TDS: ");
    Serial.print(tdsValue, 0);
    Serial.println(" ppm");

    // LCD output (minimal flicker)
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("TDS:");
    lcd.print(tdsValue, 0);
    lcd.print(" ppm");

    lcd.setCursor(0, 1);
    lcd.print("V:");
    lcd.print(averageVoltage, 2);
  }
}

// Median Filter (uses SCOUNT fixed-size temp array to avoid VLA)
int getMedianNum(int bArray[], int iFilterLen) {
  // local copy (fixed size to be safe)
  int bTab[SCOUNT];
  int i, j, bTemp;

  // copy only up to iFilterLen
  for (i = 0; i < iFilterLen && i < SCOUNT; i++) {
    bTab[i] = bArray[i];
  }

  // simple bubble sort (enough for small SCOUNT)
  for (j = 0; j < iFilterLen - 1; j++) {
    for (i = 0; i < iFilterLen - j - 1; i++) {
      if (bTab[i] > bTab[i + 1]) {
        bTemp = bTab[i];
        bTab[i] = bTab[i + 1];
        bTab[i + 1] = bTemp;
      }
    }
  }

  // return median
  if (iFilterLen % 2 == 1) {
    return bTab[iFilterLen / 2];
  } else {
    return (bTab[iFilterLen / 2] + bTab[iFilterLen / 2 - 1]) / 2;
  }
}