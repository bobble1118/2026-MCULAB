/*
 * ============================================================
 *  LAB 6 — FreeRTOS Communication
 *  Basic Task：用 Queue 做生產者－消費者
 * ============================================================
 *
 *  LAB 5 留下的問題：
 *
 *      SensorTask 把資料寫進一個全域變數，UARTTask 再去讀它。
 *      這樣有兩個隱患：
 *          1. UARTTask 可能讀到「寫到一半」的資料
 *             （結構有多個欄位時特別危險）
 *          2. 中間產生的資料會被蓋掉，UARTTask 只看得到最後一筆
 *
 *  Queue 的解法：
 *
 *      SensorTask                              UARTTask
 *      (Producer 生產者)                        (Consumer 消費者)
 *          │                                        ↑
 *          │  xQueueSend()                          │ xQueueReceive()
 *          ↓                                        │
 *      ┌───────────────────────────────────────────────┐
 *      │  Queue  [ 資料3 ][ 資料2 ][ 資料1 ]  (FIFO)    │
 *      └───────────────────────────────────────────────┘
 *
 *      · Queue 會「複製」整筆資料，所以不會讀到寫到一半的內容
 *      · 資料排隊等待，不會被蓋掉
 *      · Queue 空的時候，Consumer 自動進入 Blocked（不浪費 CPU）
 *      · Queue 滿的時候，Producer 可以選擇等待或放棄
 *
 *  接線（沿用前面的 LAB）：
 *      GPIO 25 ──[220Ω]──▶|── GND      (LED1，顯示有資料送出)
 *      GPIO 34 ── 可變電阻中間腳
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

// ============================================================
//  要透過 Queue 傳遞的資料型別
// ============================================================
//
//  用一個 struct 把「一次量測的完整結果」包在一起。
//  這正是全域變數做不到的事：Queue 保證整個 struct 一次搬完，
//  Consumer 絕不會拿到半新半舊的內容。
//
struct SensorData {
  unsigned long timestamp;   // 這筆資料是什麼時候量的
  int   adcValue;            // 可變電阻讀值
  float temperature;         // 攝氏
  float humidity;            // 百分比
  float pressure;            // hPa
  bool  sensorValid;         // BME280 是否真的有讀到
};

// ---------- Queue 的控制代碼 ----------
QueueHandle_t sensorQueue = NULL;

const int QUEUE_LENGTH = 5;   // 這個 Queue 最多能排 5 筆資料

// ---------- 感測器 ----------
Adafruit_BME280 bme;
bool sensorReady = false;

// ---------- Task 週期 ----------
const TickType_t PRODUCE_PERIOD_MS = 500;

// ============================================================
//  Producer：SensorTask
// ============================================================
void sensorTask(void *parameter) {
  SensorData data;

  while (1) {
    // ---------- 收集一筆完整的資料 ----------
    data.timestamp   = millis();
    data.adcValue    = analogRead(POT_PIN);
    data.sensorValid = sensorReady;

    if (sensorReady) {
      data.temperature = bme.readTemperature();
      data.humidity    = bme.readHumidity();
      data.pressure    = bme.readPressure() / 100.0F;
    } else {
      data.temperature = 0.0f;
      data.humidity    = 0.0f;
      data.pressure    = 0.0f;
    }

    // ---------- 送進 Queue ----------
    //
    //  xQueueSend(queue, 資料的位址, 等待時間)
    //
    //  第三個參數是「Queue 滿了的話要等多久」：
    //      0             -> 不等，滿了就立刻放棄
    //      portMAX_DELAY -> 一直等到有空位為止
    //      pdMS_TO_TICKS(100) -> 最多等 100ms
    //
    //  這裡用 100ms：等一下沒關係，但不要無限期卡住。
    //
    if (xQueueSend(sensorQueue, &data, pdMS_TO_TICKS(100)) == pdPASS) {
      // 送出成功，閃一下 LED 當作視覺回饋
      digitalWrite(LED1_PIN, HIGH);
      vTaskDelay(pdMS_TO_TICKS(20));
      digitalWrite(LED1_PIN, LOW);
    } else {
      // Queue 滿了而且等超過 100ms
      // -> 代表 Consumer 消化不夠快。這種情況一定要回報，不能默默忽略。
      Serial.println("!! Queue FULL - sample dropped");
    }

    vTaskDelay(pdMS_TO_TICKS(PRODUCE_PERIOD_MS));
  }
}

// ============================================================
//  Consumer：UARTTask
// ============================================================
void uartTask(void *parameter) {
  SensorData received;

  while (1) {
    // ---------- 從 Queue 取出資料 ----------
    //
    //  xQueueReceive(queue, 存放結果的位址, 等待時間)
    //
    //  用 portMAX_DELAY：Queue 空的時候，這個 Task 會進入 Blocked，
    //  完全不佔用 CPU，直到有資料進來才被喚醒。
    //
    //  這比「用 while 迴圈一直檢查有沒有資料」高明得多 ——
    //  那叫 polling，會白白燒掉 CPU。
    //
    if (xQueueReceive(sensorQueue, &received, portMAX_DELAY) == pdPASS) {

      Serial.print("[");
      Serial.print(received.timestamp);
      Serial.print(" ms]  ADC = ");
      Serial.print(received.adcValue);

      if (received.sensorValid) {
        Serial.print("   T = ");
        Serial.print(received.temperature, 1);
        Serial.print(" C   H = ");
        Serial.print(received.humidity, 0);
        Serial.print(" %   P = ");
        Serial.print(received.pressure, 0);
        Serial.print(" hPa");
      } else {
        Serial.print("   (BME280 not available)");
      }

      // uxQueueMessagesWaiting() 回傳 Queue 裡目前還有幾筆沒被取走。
      // 觀察這個數字可以知道生產與消費的速度是否平衡。
      Serial.print("   | queue depth = ");
      Serial.println(uxQueueMessagesWaiting(sensorQueue));
    }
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
  Serial.println("LAB6 Basic - Producer/Consumer with a Queue");
  Serial.print("BME280: ");
  Serial.println(sensorReady ? "ready" : "NOT FOUND (ADC only)");

  // ============================================================
  //  建立 Queue（一定要在 Task 啟動「之前」）
  // ============================================================
  //
  //  xQueueCreate(能排幾筆, 每筆資料多大)
  //
  //  第二個參數用 sizeof() 取得，不要自己算。
  //
  sensorQueue = xQueueCreate(QUEUE_LENGTH, sizeof(SensorData));

  // ⚠️ 一定要檢查回傳值。記憶體不足時會回傳 NULL，
  //    直接拿 NULL 去用會造成 Guru Meditation Error 當機。
  if (sensorQueue == NULL) {
    Serial.println("FATAL: failed to create queue!");
    while (1) {
      delay(1000);   // 停在這裡，不要繼續執行
    }
  }

  Serial.print("Queue created: ");
  Serial.print(QUEUE_LENGTH);
  Serial.print(" slots x ");
  Serial.print(sizeof(SensorData));
  Serial.println(" bytes");
  Serial.println();

  // 建立 Task。Consumer 的優先權設得比 Producer 高一點，
  // 這樣資料一進 Queue 就會被盡快取走，Queue 不容易堆積。
  xTaskCreatePinnedToCore(sensorTask, "SensorTask", 4096, NULL, 1, NULL, 1);
  xTaskCreatePinnedToCore(uartTask,   "UARTTask",   4096, NULL, 2, NULL, 1);
}

void loop() {
  vTaskDelay(pdMS_TO_TICKS(1000));
}
