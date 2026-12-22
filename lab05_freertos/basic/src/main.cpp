/*
 * ============================================================
 *  LAB 5 — FreeRTOS Fundamentals
 *  Basic Task：把一個 loop() 拆成三個 Task
 * ============================================================
 *
 *  LAB 4 的困境：
 *
 *      void loop() {
 *          read_sensor();     // 想要每 100 ms
 *          update_led();      // 想要每 500 ms
 *          send_uart();       // 想要每 1000 ms
 *      }
 *
 *      三件事週期都不同，全部擠在一個 loop() 裡，
 *      每件事都要自己記一個 lastXxxMs 變數，還要小心不能互相拖累。
 *      十件事的時候就無法管理了。
 *
 *  FreeRTOS 的解法：讓每件事變成獨立的 Task
 *
 *                 FreeRTOS Scheduler
 *                        │
 *          ┌─────────────┼─────────────┐
 *          │             │             │
 *      SensorTask     LEDTask      UARTTask
 *       (100 ms)      (500 ms)     (1000 ms)
 *
 *      每個 Task 都寫成「自己的無窮迴圈」，
 *      看起來就像每個 Task 各自獨占一顆 CPU。
 *
 *  Task 的三種狀態：
 *
 *      Running  ── 正在使用 CPU（每顆核心同時只有一個）
 *         │  呼叫 vTaskDelay()
 *         ↓
 *      Blocked  ── 在等待（等時間到、等資料、等資源）
 *         │  等待條件滿足
 *         ↓
 *      Ready    ── 準備好了，等排程器挑中它
 *         │  排程器選中
 *         ↓
 *      Running
 *
 *  關鍵觀念：vTaskDelay() 和 delay() 完全不同！
 *
 *      delay(500)         -> CPU 空轉 500ms，什麼都不做（浪費）
 *      vTaskDelay(500ms)  -> 這個 Task 進入 Blocked，
 *                            CPU 立刻讓給其他 Task 用（不浪費）
 *
 *  接線（沿用前面的 LAB）：
 *      GPIO 25 ──[220Ω]──▶|── GND      (LED1)
 *      GPIO 34 ── 可變電阻中間腳         (當作感測器)
 *
 *  開發板：ESP32-DevKit (ESP32-WROOM-32)
 * ============================================================
 */

#include <Arduino.h>

// ---------- 腳位定義 ----------
const int LED1_PIN = 25;
const int POT_PIN  = 34;

// ---------- Task 週期 ----------
const TickType_t LED_PERIOD_MS    = 500;
const TickType_t SENSOR_PERIOD_MS = 100;
const TickType_t UART_PERIOD_MS   = 1000;

// ---------- 共用資料 ----------
// SensorTask 寫入，UARTTask 讀取。
//
// ⚠️ 這是「共用變數」，不是安全的做法。
//    現在只是一個 int，讀寫剛好是不可分割的單一動作，所以還不會出事。
//    但如果是一個包含多個欄位的結構呢？
//    UARTTask 可能讀到「一半是新的、一半是舊的」資料。
//    LAB 6 會用 Queue 正確解決這個問題。
volatile int latestSensorValue = 0;

// ============================================================
//  Task 1：LED Task — 每 500 ms 反轉一次 LED
// ============================================================
//
//  Task 函式的簽章「必須」是 void functionName(void *parameter)
//
void ledTask(void *parameter) {
  bool ledOn = false;

  // Task 函式「永遠不可以 return」。必須是無窮迴圈。
  // 如果 return 了，FreeRTOS 會直接讓系統當機重開。
  while (1) {
    ledOn = !ledOn;
    digitalWrite(LED1_PIN, ledOn ? HIGH : LOW);

    // pdMS_TO_TICKS() 把毫秒換算成 FreeRTOS 的「tick」數。
    // ESP32 Arduino 的 tick 頻率是 1000 Hz，所以 1 tick = 1 ms，
    // 但還是要用這個巨集，這樣換到別的平台才不會出錯。
    vTaskDelay(pdMS_TO_TICKS(LED_PERIOD_MS));
  }
}

// ============================================================
//  Task 2：Sensor Task — 每 100 ms 讀一次可變電阻
// ============================================================
void sensorTask(void *parameter) {
  while (1) {
    latestSensorValue = analogRead(POT_PIN);
    vTaskDelay(pdMS_TO_TICKS(SENSOR_PERIOD_MS));
  }
}

// ============================================================
//  Task 3：UART Task — 每 1000 ms 回報一次
// ============================================================
void uartTask(void *parameter) {
  while (1) {
    // 印出開機時間，方便驗證每個 Task 的週期是否正確
    Serial.print("[");
    Serial.print(millis());
    Serial.print(" ms] sensor = ");
    Serial.print(latestSensorValue);

    // uxTaskGetStackHighWaterMark(NULL) 回傳「這個 Task 的堆疊
    // 從啟動到現在，最少還剩多少沒被用過」（單位：byte）。
    // 這個數字太小就代表堆疊快爆了，要調大。
    Serial.print("   (UARTTask stack free: ");
    Serial.print(uxTaskGetStackHighWaterMark(NULL));
    Serial.println(" bytes)");

    vTaskDelay(pdMS_TO_TICKS(UART_PERIOD_MS));
  }
}

void setup() {
  Serial.begin(115200);
  delay(1000);

  pinMode(LED1_PIN, OUTPUT);
  digitalWrite(LED1_PIN, LOW);

  analogReadResolution(12);
  analogSetAttenuation(ADC_11db);

  Serial.println();
  Serial.println("LAB5 Basic - Three FreeRTOS tasks");
  Serial.println("LED 500ms | Sensor 100ms | UART 1000ms");
  Serial.print("setup() is running in task: ");
  Serial.print(pcTaskGetName(NULL));          // 會印出 "loopTask"
  Serial.print("  on core ");
  Serial.println(xPortGetCoreID());
  Serial.println();

  // ============================================================
  //  建立三個 Task
  // ============================================================
  //
  //  xTaskCreatePinnedToCore(
  //      函式,          <- Task 要執行的函式
  //      名稱,          <- 除錯用的名字（會出現在錯誤訊息裡）
  //      堆疊大小,      <- ⚠️ 在 ESP32 上單位是「byte」，不是 word！
  //      參數,          <- 傳給 Task 的參數，不用就給 NULL
  //      優先權,        <- 數字越大越優先。0 是最低（給 idle task 用）
  //      控制代碼,      <- 之後要操作這個 Task 才需要，不用就給 NULL
  //      核心編號       <- 0 或 1。ESP32 有兩顆核心
  //  );
  //
  //  ⚠️ 堆疊大小給太小是初學者最常見的當機原因。
  //     2048 byte 是安全的起點。有用到 Serial.print 的建議 4096。
  //
  //  為什麼全部釘在 Core 1？
  //     ESP32 有兩顆核心，Arduino 的 setup()/loop() 跑在 Core 1。
  //     全部放同一顆核心，行為才單純、才好觀察排程。
  //     （Core 0 主要給 Wi-Fi/藍牙的系統程式用。）
  //
  xTaskCreatePinnedToCore(ledTask,    "LEDTask",    2048, NULL, 1, NULL, 1);
  xTaskCreatePinnedToCore(sensorTask, "SensorTask", 2048, NULL, 1, NULL, 1);
  xTaskCreatePinnedToCore(uartTask,   "UARTTask",   4096, NULL, 1, NULL, 1);

  // 注意：這裡不需要「啟動排程器」。
  // 在 ESP32 Arduino 上，FreeRTOS 排程器在 setup() 執行前就已經跑起來了。
  // 你的 setup()/loop() 本身就是一個名叫 loopTask 的 Task。
}

void loop() {
  // ============================================================
  //  loop() 現在沒事做了
  // ============================================================
  //
  //  三件事都交給三個 Task 處理了。
  //
  //  ⚠️ 但 loop() 裡「一定」要有 delay 或 vTaskDelay。
  //     空的 loop(){} 會讓 loopTask 全速空轉，吃掉整顆核心的時間，
  //     並觸發 FreeRTOS 的看門狗 (Task watchdog)。
  //
  vTaskDelay(pdMS_TO_TICKS(1000));
}
