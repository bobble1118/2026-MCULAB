/*
 * ============================================================
 *  LAB 6 — FreeRTOS Communication
 *  Advanced Task：Queue + Semaphore + Mutex
 * ============================================================
 *
 *  系統架構：
 *
 *      SensorTask ──────► sensorQueue ──────► ControlTask
 *      (Producer)                              (Consumer)
 *                                                  │
 *      ButtonTask                                  ▼
 *          │ 按鈕中斷                          LED / PWM
 *          ▼
 *      buttonSemaphore ──────► ButtonTask 被喚醒
 *                                   │
 *                                   ▼
 *                             切換控制模式
 *
 *      所有 Task 都要用 Serial 輸出
 *          ──► 用 serialMutex 保護，避免訊息交錯
 *
 *  三種機制的分工（本 LAB 的核心）：
 *
 *      機制         主要用途              本程式中的例子
 *      ─────────   ──────────────────   ────────────────────────
 *      Queue       「傳資料」             SensorTask 把量測結果給 ControlTask
 *      Semaphore   「同步 / 事件通知」     ISR 通知 ButtonTask「按鈕被按了」
 *      Mutex       「保護共用資源」        避免多個 Task 同時用 Serial
 *
 *  Semaphore 的關鍵價值：
 *
 *      ISR 裡不能做 Serial.print，也不能做複雜的事。
 *      所以 ISR 只「給出」一個 Semaphore，
 *      等待中的 Task 就被喚醒，去做真正的工作。
 *
 *          按鈕中斷 -> xSemaphoreGiveFromISR() -> Task 從 Blocked 變 Ready
 *
 *      這比「ISR 設旗標 + loop() 輪詢」更有效率：
 *      Task 在等待時完全不佔 CPU。
 *
 *  接線（沿用前面所有 LAB）：
 *      GPIO 25 ──[220Ω]──▶|── GND      (LED1，狀態指示)
 *      GPIO 27 ──[220Ω]──▶|── GND      (LED3，PWM 亮度)
 *      GPIO  4 ──[Button]── GND        (按鈕，切換模式)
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
const int LED_PWM_PIN = 27;
const int BTN1_PIN    = 4;
const int POT_PIN     = 34;
const int I2C_SDA_PIN = 21;
const int I2C_SCL_PIN = 22;

// ---------- PWM 參數 ----------
const int PWM_FREQ     = 5000;
const int PWM_RES_BITS = 8;
const int PWM_MAX_DUTY = 255;
const int PWM_CHANNEL  = 0;

#if ESP_ARDUINO_VERSION_MAJOR >= 3
  #define PWM_TARGET  LED_PWM_PIN
#else
  #define PWM_TARGET  PWM_CHANNEL
#endif

// ============================================================
//  Queue 傳遞的資料
// ============================================================
struct SensorData {
  unsigned long timestamp;
  int   adcValue;
  float temperature;
  bool  sensorValid;
};

// ============================================================
//  三種 FreeRTOS 物件
// ============================================================
QueueHandle_t     sensorQueue     = NULL;   // 傳資料
SemaphoreHandle_t buttonSemaphore = NULL;   // 同步 / 事件通知
SemaphoreHandle_t serialMutex     = NULL;   // 保護共用資源 (Serial)

// ---------- 控制模式 ----------
// Mode 0：LED 亮度跟隨可變電阻
// Mode 1：LED 固定 50% 亮度
// Mode 2：LED 全暗
enum ControlMode { MODE_FOLLOW_POT, MODE_FIXED_50, MODE_OFF, MODE_COUNT };
volatile int controlMode = MODE_FOLLOW_POT;
const char *MODE_NAME[MODE_COUNT] = { "FOLLOW_POT", "FIXED_50%", "OFF" };

// ---------- 感測器 ----------
Adafruit_BME280 bme;
bool sensorReady = false;

// 按鈕去彈跳
volatile unsigned long lastButtonMs = 0;
const unsigned long DEBOUNCE_MS = 250;

// ============================================================
//  安全的 Serial 輸出（用 Mutex 保護）
// ============================================================
//
//  為什麼需要這個？
//
//      Serial.print() 不是「不可分割」的動作。
//      TaskA 印到一半可能被 TaskB 搶走 CPU，結果變成：
//
//          [1234 ms] AD[Button] Mode changed
//          C = 2048
//
//      訊息交錯，完全看不懂。
//
//  Mutex 的作用：
//      同一時間只有一個 Task 能「持有」這把鎖。
//      其他 Task 想印就得先等前一個印完並還鎖。
//
//  ⚠️ Mutex 和 Semaphore 長得很像，但用途不同：
//      Mutex 有「擁有者」的概念 —— 誰拿的鎖，誰才能還。
//      Semaphore 沒有，任何人都可以 give。
//
void safePrintln(const char *msg) {
  // xSemaphoreTake(鎖, 最多等多久)
  if (xSemaphoreTake(serialMutex, pdMS_TO_TICKS(100)) == pdTRUE) {
    Serial.println(msg);
    xSemaphoreGive(serialMutex);      // ⚠️ 一定要還！忘記還會讓其他 Task 永遠卡住
  }
  // 拿不到鎖就放棄這次輸出。
  // 對 log 訊息來說，「漏印一行」遠比「整個系統卡住」好。
}

// ============================================================
//  ISR：按鈕中斷
// ============================================================
void IRAM_ATTR onButtonPress() {
  unsigned long now = millis();
  if (now - lastButtonMs < DEBOUNCE_MS) {
    return;
  }
  lastButtonMs = now;

  // ---------- 從 ISR 給出 Semaphore ----------
  //
  //  注意函式名稱結尾的 FromISR —— 在 ISR 裡「必須」用這個版本。
  //  一般的 xSemaphoreGive() 在 ISR 中呼叫會造成當機。
  //
  //  xHigherPriorityTaskWoken 的用途：
  //      如果被喚醒的 Task 優先權比「目前被中斷的 Task」還高，
  //      FreeRTOS 會把它設成 pdTRUE，
  //      我們就在 ISR 結束時要求立刻切換過去，而不是等下一個 tick。
  //
  BaseType_t xHigherPriorityTaskWoken = pdFALSE;
  xSemaphoreGiveFromISR(buttonSemaphore, &xHigherPriorityTaskWoken);

  if (xHigherPriorityTaskWoken == pdTRUE) {
    portYIELD_FROM_ISR();
  }
}

// ============================================================
//  Task 1：ButtonTask — 等待 Semaphore
// ============================================================
void buttonTask(void *parameter) {
  char msg[64];

  while (1) {
    // ---------- 等待 Semaphore ----------
    //
    //  這一行會讓 Task 進入 Blocked 狀態，「完全不佔用 CPU」，
    //  直到 ISR 呼叫 xSemaphoreGiveFromISR() 把它喚醒。
    //
    //  對比 LAB 2 的做法（ISR 設旗標，loop() 一直檢查），
    //  這裡的 Task 在等待期間是真的在睡覺。
    //
    if (xSemaphoreTake(buttonSemaphore, portMAX_DELAY) == pdTRUE) {

      controlMode = (controlMode + 1) % MODE_COUNT;

      snprintf(msg, sizeof(msg), ">>> [Button] Mode -> %s",
               MODE_NAME[controlMode]);
      safePrintln(msg);

      // 用 LED1 短閃一下表示模式已切換
      digitalWrite(LED1_PIN, HIGH);
      vTaskDelay(pdMS_TO_TICKS(50));
      digitalWrite(LED1_PIN, LOW);
    }
  }
}

// ============================================================
//  Task 2：SensorTask — Producer
// ============================================================
void sensorTask(void *parameter) {
  SensorData data;

  while (1) {
    data.timestamp   = millis();
    data.adcValue    = analogRead(POT_PIN);
    data.sensorValid = sensorReady;
    data.temperature = sensorReady ? bme.readTemperature() : 0.0f;

    if (xQueueSend(sensorQueue, &data, pdMS_TO_TICKS(50)) != pdPASS) {
      safePrintln("!! Queue full - sample dropped");
    }

    vTaskDelay(pdMS_TO_TICKS(200));
  }
}

// ============================================================
//  Task 3：ControlTask — Consumer，依模式驅動 LED/PWM
// ============================================================
void controlTask(void *parameter) {
  SensorData received;
  char msg[96];
  int lastDuty = -1;

  while (1) {
    if (xQueueReceive(sensorQueue, &received, portMAX_DELAY) == pdPASS) {

      // ---------- 依目前模式決定 PWM duty ----------
      int duty = 0;
      switch (controlMode) {
        case MODE_FOLLOW_POT:
          duty = map(received.adcValue, 0, 4095, 0, PWM_MAX_DUTY);
          duty = constrain(duty, 0, PWM_MAX_DUTY);
          break;
        case MODE_FIXED_50:
          duty = PWM_MAX_DUTY / 2;
          break;
        case MODE_OFF:
          duty = 0;
          break;
      }

      ledcWrite(PWM_TARGET, duty);

      // 只在亮度明顯改變時輸出，避免洗版
      if (abs(duty - lastDuty) > 3) {
        lastDuty = duty;
        if (received.sensorValid) {
          snprintf(msg, sizeof(msg),
                   "[%lu ms] mode=%s  ADC=%d  duty=%d  T=%.1fC",
                   received.timestamp, MODE_NAME[controlMode],
                   received.adcValue, duty, received.temperature);
        } else {
          snprintf(msg, sizeof(msg),
                   "[%lu ms] mode=%s  ADC=%d  duty=%d  (no BME280)",
                   received.timestamp, MODE_NAME[controlMode],
                   received.adcValue, duty);
        }
        safePrintln(msg);
      }
    }
  }
}

void setup() {
  Serial.begin(115200);
  delay(1000);

  pinMode(LED1_PIN, OUTPUT);
  pinMode(BTN1_PIN, INPUT_PULLUP);
  digitalWrite(LED1_PIN, LOW);

  analogReadResolution(12);
  analogSetAttenuation(ADC_11db);

#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcAttach(LED_PWM_PIN, PWM_FREQ, PWM_RES_BITS);
#else
  ledcSetup(PWM_CHANNEL, PWM_FREQ, PWM_RES_BITS);
  ledcAttachPin(LED_PWM_PIN, PWM_CHANNEL);
#endif
  ledcWrite(PWM_TARGET, 0);

  Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN);
  if (bme.begin(0x76) || bme.begin(0x77)) {
    sensorReady = true;
  }

  Serial.println();
  Serial.println("LAB6 Advanced - Queue + Semaphore + Mutex");
  Serial.print("BME280: ");
  Serial.println(sensorReady ? "ready" : "NOT FOUND (ADC only)");

  // ============================================================
  //  建立三種物件（一定要在 Task 啟動之前）
  // ============================================================
  sensorQueue     = xQueueCreate(5, sizeof(SensorData));  // 傳資料
  buttonSemaphore = xSemaphoreCreateBinary();             // 事件通知
  serialMutex     = xSemaphoreCreateMutex();              // 保護共用資源

  // ⚠️ 三個都要檢查。任何一個是 NULL 都會在之後造成當機。
  if (sensorQueue == NULL || buttonSemaphore == NULL || serialMutex == NULL) {
    Serial.println("FATAL: failed to create RTOS objects!");
    while (1) {
      delay(1000);
    }
  }

  // ⚠️ 注意：xSemaphoreCreateBinary() 建立出來的 Semaphore
  //    「一開始是空的」（不能立刻 Take）。這正是我們要的：
  //    ButtonTask 一啟動就會進入 Blocked，等按鈕按下才被喚醒。

  attachInterrupt(digitalPinToInterrupt(BTN1_PIN), onButtonPress, FALLING);

  Serial.println("Press the button to change control mode.");
  Serial.println("Turn the potentiometer in FOLLOW_POT mode.");
  Serial.println();

  // ButtonTask 優先權最高：使用者按鍵要最即時
  xTaskCreatePinnedToCore(buttonTask,  "ButtonTask",  4096, NULL, 3, NULL, 1);
  xTaskCreatePinnedToCore(controlTask, "ControlTask", 4096, NULL, 2, NULL, 1);
  xTaskCreatePinnedToCore(sensorTask,  "SensorTask",  4096, NULL, 1, NULL, 1);
}

void loop() {
  vTaskDelay(pdMS_TO_TICKS(1000));
}
