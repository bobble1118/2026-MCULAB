/*
 * ============================================================
 *  LAB 4 — UART & I2C Communication
 *  Advanced Task：擴充指令解析器 + 週期性感測資料回報
 * ============================================================
 *
 *  完整系統流程：
 *
 *      BME280 感測器
 *          ↓  I2C
 *        ESP32
 *          ↓  處理 / 格式化
 *         UART
 *          ↓
 *          PC (Serial Monitor)
 *
 *  指令集：
 *      LED ON       LED 亮
 *      LED OFF      LED 滅
 *      LED BLINK    LED 以 2 Hz 閃爍（非阻塞）
 *      GET ADC      回報可變電阻的 ADC 讀值
 *      GET SENSOR   立刻讀一次感測器
 *      REPORT ON    開始每 2 秒自動回報感測資料
 *      REPORT OFF   停止自動回報
 *      STATUS       回報系統整體狀態
 *      HELP         列出所有指令
 *
 *  接線（沿用前面所有 LAB）：
 *      GPIO 25 ──[220Ω]──▶|── GND      (LED1)
 *      GPIO 34 ── 可變電阻中間腳         (ADC)
 *      GPIO 21 / 22 ── BME280 SDA / SCL
 *
 *  開發板：ESP32-DevKit (ESP32-WROOM-32)
 * ============================================================
 */

#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_BME280.h>

// ---------- 腳位定義 ----------
const int LED1_PIN    = 25;
const int POT_PIN     = 34;
const int I2C_SDA_PIN = 21;
const int I2C_SCL_PIN = 22;

// ---------- LED 模式 ----------
// 又是狀態機。和 LAB 1 Advanced 是同一個概念，只是改由 UART 指令切換。
enum LedMode { LED_MODE_OFF, LED_MODE_ON, LED_MODE_BLINK };
LedMode ledMode = LED_MODE_OFF;

const unsigned long BLINK_INTERVAL_MS = 250;   // 250ms 反轉 -> 2 Hz
unsigned long lastBlinkMs = 0;
bool blinkLedOn = false;

// ---------- 感測器 ----------
Adafruit_BME280 bme;
bool sensorReady = false;

bool reportEnabled = false;
unsigned long lastReportMs = 0;
const unsigned long REPORT_INTERVAL_MS = 2000;

// ---------- 指令緩衝區 ----------
const int CMD_BUFFER_SIZE = 32;
char cmdBuffer[CMD_BUFFER_SIZE];
int  cmdLength = 0;

void toUpperCaseInPlace(char *s) {
  for (int i = 0; s[i] != '\0'; i++) {
    s[i] = toupper(s[i]);
  }
}

// ---------- 讀取並印出一次感測資料 ----------
void printSensorReading() {
  if (!sensorReady) {
    Serial.println("ERROR: sensor not available");
    return;
  }

  float temperature = bme.readTemperature();
  float humidity    = bme.readHumidity();
  float pressure    = bme.readPressure() / 100.0F;

  Serial.print("Temperature : ");
  Serial.print(temperature, 1);
  Serial.println(" C");

  Serial.print("Humidity    : ");
  Serial.print(humidity, 0);
  Serial.println(" %");

  Serial.print("Pressure    : ");
  Serial.print(pressure, 0);
  Serial.println(" hPa");
}

// ============================================================
//  指令解析器
// ============================================================
//
//  依然刻意保持簡單：strcmp() 逐一比對。
//  指令變多了，但結構沒有變複雜 —— 這是刻意的。
//  不要為了「看起來厲害」而改寫成表格驅動或函式指標。
//
void executeCommand(char *cmd) {
  toUpperCaseInPlace(cmd);

  if (strcmp(cmd, "LED ON") == 0) {
    ledMode = LED_MODE_ON;
    digitalWrite(LED1_PIN, HIGH);
    Serial.println("OK: LED ON");

  } else if (strcmp(cmd, "LED OFF") == 0) {
    ledMode = LED_MODE_OFF;
    digitalWrite(LED1_PIN, LOW);
    Serial.println("OK: LED OFF");

  } else if (strcmp(cmd, "LED BLINK") == 0) {
    ledMode = LED_MODE_BLINK;
    lastBlinkMs = millis();
    blinkLedOn = false;
    Serial.println("OK: LED BLINK (2 Hz)");

  } else if (strcmp(cmd, "GET ADC") == 0) {
    int adcValue = analogRead(POT_PIN);
    uint32_t mv  = analogReadMilliVolts(POT_PIN);
    Serial.print("ADC = ");
    Serial.print(adcValue);
    Serial.print("  (");
    Serial.print(mv / 1000.0f, 3);
    Serial.println(" V)");

  } else if (strcmp(cmd, "GET SENSOR") == 0) {
    printSensorReading();

  } else if (strcmp(cmd, "REPORT ON") == 0) {
    reportEnabled = true;
    lastReportMs = millis();
    Serial.println("OK: periodic report enabled (every 2 s)");

  } else if (strcmp(cmd, "REPORT OFF") == 0) {
    reportEnabled = false;
    Serial.println("OK: periodic report disabled");

  } else if (strcmp(cmd, "STATUS") == 0) {
    Serial.println("--- STATUS ---");
    Serial.print("LED mode : ");
    if      (ledMode == LED_MODE_ON)    Serial.println("ON");
    else if (ledMode == LED_MODE_BLINK) Serial.println("BLINK");
    else                                Serial.println("OFF");
    Serial.print("Sensor   : ");
    Serial.println(sensorReady ? "ready" : "NOT FOUND");
    Serial.print("Report   : ");
    Serial.println(reportEnabled ? "ON" : "OFF");
    Serial.print("Uptime   : ");
    Serial.print(millis() / 1000);
    Serial.println(" s");
    Serial.println("--------------");

  } else if (strcmp(cmd, "HELP") == 0) {
    Serial.println("--- COMMANDS ---");
    Serial.println("LED ON | LED OFF | LED BLINK");
    Serial.println("GET ADC | GET SENSOR");
    Serial.println("REPORT ON | REPORT OFF");
    Serial.println("STATUS | HELP");
    Serial.println("----------------");

  } else {
    Serial.print("ERROR: unknown command '");
    Serial.print(cmd);
    Serial.println("'  (type HELP)");
  }
}

void setup() {
  Serial.begin(115200);
  delay(1000);

  pinMode(LED1_PIN, OUTPUT);
  digitalWrite(LED1_PIN, LOW);

  analogReadResolution(12);
  analogSetAttenuation(ADC_11db);

  Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN);

  if (bme.begin(0x76) || bme.begin(0x77)) {
    sensorReady = true;
  }

  Serial.println();
  Serial.println("LAB4 Advanced - Command parser + sensor report");
  Serial.print("Sensor: ");
  Serial.println(sensorReady ? "ready" : "NOT FOUND (check wiring)");
  Serial.println("Type HELP for the command list.");
  Serial.print("> ");
}

void loop() {
  unsigned long now = millis();

  // ============================================================
  //  工作 1：接收並解析 UART 指令
  // ============================================================
  while (Serial.available() > 0) {
    char c = Serial.read();

    if (c == '\n' || c == '\r') {
      if (cmdLength > 0) {
        cmdBuffer[cmdLength] = '\0';
        Serial.println(cmdBuffer);
        executeCommand(cmdBuffer);
        cmdLength = 0;
        Serial.print("> ");
      }
    } else if (cmdLength < CMD_BUFFER_SIZE - 1) {
      cmdBuffer[cmdLength] = c;
      cmdLength++;
    } else {
      Serial.println();
      Serial.println("ERROR: command too long");
      cmdLength = 0;
      Serial.print("> ");
    }
  }

  // ============================================================
  //  工作 2：LED BLINK 模式（非阻塞）
  // ============================================================
  //
  //  注意這裡完全沒有 delay()。
  //  所以即使 LED 正在閃爍，指令輸入依然即時回應。
  //  這就是 LAB 1 學到的非阻塞計時在真實系統中的價值。
  //
  if (ledMode == LED_MODE_BLINK) {
    if (now - lastBlinkMs >= BLINK_INTERVAL_MS) {
      lastBlinkMs = now;
      blinkLedOn = !blinkLedOn;
      digitalWrite(LED1_PIN, blinkLedOn ? HIGH : LOW);
    }
  }

  // ============================================================
  //  工作 3：週期性感測資料回報
  // ============================================================
  if (reportEnabled && (now - lastReportMs >= REPORT_INTERVAL_MS)) {
    lastReportMs = now;
    Serial.println();
    printSensorReading();
    Serial.print("> ");
  }

  // ============================================================
  //  想一想（銜接 LAB 5）
  // ============================================================
  //
  //  這個 loop() 現在要同時做三件事，而且三件事的週期都不同：
  //      · 指令輸入   -> 要越快越好
  //      · LED 閃爍   -> 每 250 ms
  //      · 感測器回報 -> 每 2000 ms
  //
  //  現在只有三件事還算好管理。如果變成十件事呢？
  //  每件事都要自己記一個 lastXxxMs 變數，還要小心不能互相拖累。
  //
  //  LAB 5 會用 FreeRTOS 把這三件事拆成三個獨立的 Task。
  //
}
