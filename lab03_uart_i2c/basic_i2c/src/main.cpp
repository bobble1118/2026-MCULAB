/*
 * ============================================================
 *  LAB 4 — UART & I2C Communication
 *  Basic Task B：用 I2C 讀取 BME280 感測器
 * ============================================================
 *
 *  目標行為：
 *      每 2 秒讀取一次溫度 / 濕度 / 氣壓並印到 Serial Monitor。
 *
 *  I2C 基本觀念：
 *
 *      只用「兩條線」就能掛上很多顆晶片：
 *
 *          ESP32 (Master)          BME280 (Slave)      OLED (Slave)
 *          ┌────────┐              ┌─────────┐        ┌─────────┐
 *   GPIO21 │  SDA   ├──────┬───────┤   SDA   │   ┌────┤   SDA   │
 *          │        │      └───────┼─────────┼───┘    │         │
 *   GPIO22 │  SCL   ├──────┬───────┤   SCL   │   ┌────┤   SCL   │
 *          └────────┘      └───────┼─────────┼───┘    └─────────┘
 *                                  位址 0x76         位址 0x3C
 *
 *      · SDA (Serial Data)  = 資料線，雙向
 *      · SCL (Serial Clock) = 時脈線，由 Master 產生 -> 同步 (Synchronous)
 *      · Master（主控，這裡是 ESP32）發起所有通訊
 *      · Slave（從屬，這裡是感測器）只在被叫到時回應
 *      · 每顆 Slave 有唯一的「裝置位址 (Device Address)」
 *        -> Master 靠位址決定要跟哪一顆說話
 *      · 每顆 Slave 內部有很多「暫存器 (Register)」，
 *        每個暫存器有編號，存放不同的資料或設定
 *
 *      讀一次感測器實際上是：
 *          「Master 呼叫位址 0x76 -> 指定要讀哪個暫存器 -> Slave 回傳內容」
 *
 *  需要的函式庫（platformio.ini 已寫好，會自動安裝）：
 *      · Adafruit BME280 Library
 *      · Adafruit Unified Sensor      <- 前者的相依套件，不能少
 *
 *  接線：
 *      ESP32 3V3    ── BME280 VIN    (⚠️ 接 3.3V，不要接 5V)
 *      ESP32 GND    ── BME280 GND
 *      ESP32 GPIO21 ── BME280 SDA
 *      ESP32 GPIO22 ── BME280 SCL
 *
 *      ⚠️ 不同廠商的模組腳位順序不同，請看模組上的絲印文字。
 *
 *  開發板：ESP32-DevKit (ESP32-WROOM-32)
 * ============================================================
 */

#include <Arduino.h>
#include <Wire.h>              // Arduino 內建的 I2C 函式庫
#include <Adafruit_Sensor.h>
#include <Adafruit_BME280.h>

// ---------- I2C 腳位 ----------
// GPIO 21 / 22 是 ESP32 Arduino 的預設 I2C 腳位，
// 所以其實可以直接呼叫 Wire.begin() 不帶參數。
// 這裡明確寫出來，是為了讓你知道它們是可以改的。
const int I2C_SDA_PIN = 21;
const int I2C_SCL_PIN = 22;

// ---------- BME280 裝置位址 ----------
// ⚠️ 常見的兩個位址：
//      0x76 -> 多數淘寶/露天的 GY-BME280 模組
//      0x77 -> Adafruit 原廠模組
//    程式會自動兩個都試，所以你不必事先知道是哪一個。
const uint8_t BME280_ADDR_PRIMARY   = 0x76;
const uint8_t BME280_ADDR_SECONDARY = 0x77;

Adafruit_BME280 bme;
bool sensorReady = false;

// ---------- 非阻塞計時 ----------
unsigned long lastReadMs = 0;
const unsigned long READ_INTERVAL_MS = 2000;

// ============================================================
//  I2C Scanner：掃描匯流排上有哪些裝置
// ============================================================
//
//  這是 I2C 除錯的第一個動作，務必學會。
//  它會逐一「呼叫」0x01 ~ 0x7E 每個位址，看有沒有裝置回應。
//
void scanI2CBus() {
  Serial.println("Scanning I2C bus...");
  int deviceCount = 0;

  for (uint8_t address = 1; address < 127; address++) {
    Wire.beginTransmission(address);
    // endTransmission() 回傳 0 代表「有裝置回應了 ACK」
    if (Wire.endTransmission() == 0) {
      Serial.print("  Found device at 0x");
      if (address < 16) Serial.print("0");
      Serial.println(address, HEX);
      deviceCount++;
    }
  }

  if (deviceCount == 0) {
    Serial.println("  No I2C device found!");
    Serial.println("  Check: VIN/GND connected? SDA/SCL swapped?");
  } else {
    Serial.print("  Total: ");
    Serial.print(deviceCount);
    Serial.println(" device(s)");
  }
  Serial.println();
}

void setup() {
  Serial.begin(115200);
  delay(1000);

  Serial.println();
  Serial.println("LAB4 Basic B - BME280 over I2C");

  // ---------- 啟動 I2C ----------
  Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN);

  // 先掃描，讓你知道感測器到底在不在
  scanI2CBus();

  // ---------- 初始化感測器 ----------
  // 兩個常見位址都試一次，省去學生自己判斷的麻煩
  if (bme.begin(BME280_ADDR_PRIMARY)) {
    sensorReady = true;
    Serial.println("BME280 found at 0x76");
  } else if (bme.begin(BME280_ADDR_SECONDARY)) {
    sensorReady = true;
    Serial.println("BME280 found at 0x77");
  } else {
    Serial.println("ERROR: BME280 not found!");
    Serial.println("  1. Check wiring (VIN=3V3, GND, SDA=21, SCL=22)");
    Serial.println("  2. Check the scan result above");
    Serial.println("  3. Your module may be a BMP280 (no humidity)");
  }

  Serial.println();
}

void loop() {
  if (!sensorReady) {
    // 感測器沒接上時，每 3 秒提醒一次，不要瘋狂洗版
    Serial.println("Sensor not ready. Fix wiring and press EN to restart.");
    delay(3000);
    return;
  }

  unsigned long now = millis();
  if (now - lastReadMs >= READ_INTERVAL_MS) {
    lastReadMs = now;

    // ---------- 讀取三個物理量 ----------
    // 這三行的背後，函式庫各做了一次完整的 I2C 交易：
    //     指定裝置位址 -> 指定暫存器 -> 讀回原始值 -> 套用校正公式
    float temperature = bme.readTemperature();      // 攝氏
    float humidity    = bme.readHumidity();         // 百分比
    float pressure    = bme.readPressure() / 100.0F;// Pa -> hPa

    Serial.print("Temperature : ");
    Serial.print(temperature, 1);
    Serial.println(" C");

    Serial.print("Humidity    : ");
    Serial.print(humidity, 0);
    Serial.println(" %");

    Serial.print("Pressure    : ");
    Serial.print(pressure, 0);
    Serial.println(" hPa");

    Serial.println();
  }
}
