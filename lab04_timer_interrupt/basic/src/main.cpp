/*
 * ============================================================
 *  LAB 2 — Timer & Interrupt
 *  Basic Task：硬體 Timer 中斷 + 按鈕外部中斷
 * ============================================================
 *
 *  目標行為：
 *      · 硬體 Timer 中斷負責讓 LED 週期閃爍
 *      · 按鈕外部中斷負責切換閃爍頻率
 *
 *      Mode 1 -> 1 Hz   (每 500 ms 反轉一次)
 *      Mode 2 -> 2 Hz   (每 250 ms 反轉一次)
 *      Mode 3 -> 4 Hz   (每 125 ms 反轉一次)
 *
 *  兩種中斷來源：
 *
 *      硬體 Timer ──(時間到)──> Timer ISR ──> 反轉 LED
 *      按鈕 GPIO  ──(falling)─> GPIO  ISR ──> 設定「請切換模式」旗標
 *                                                    │
 *                                              loop() 看到旗標才真正切換
 *
 *  ⚠️ ISR 設計原則：ISR 要「短」。
 *      ISR 執行期間，其他中斷會被延遲，主程式完全停擺。
 *      所以 ISR 裡只做最小的事（設旗標 / 反轉一支腳），
 *      真正的工作（Serial 輸出、重設 Timer）留給 loop()。
 *
 *  接線：
 *      GPIO 25 ──[220Ω]──▶|── GND      (LED1，閃爍用)
 *      GPIO  4 ──[Button]── GND        (按鈕，切換模式)
 *
 *  開發板：ESP32-DevKit (ESP32-WROOM-32)
 * ============================================================
 */

#include <Arduino.h>

// ---------- 腳位定義 ----------
const int LED1_PIN = 25;
const int BTN1_PIN = 4;

// ---------- 閃爍模式 ----------
// 每個模式對應「LED 反轉一次」所需的微秒數。
// 頻率 1 Hz 代表一個完整週期 1 秒 = 亮 0.5 秒 + 滅 0.5 秒，
// 所以「反轉間隔」是 500000 微秒。
const uint64_t MODE_INTERVAL_US[3] = {
  500000,   // Mode 0 -> 1 Hz
  250000,   // Mode 1 -> 2 Hz
  125000    // Mode 2 -> 4 Hz
};
const char *MODE_NAME[3] = { "1 Hz", "2 Hz", "4 Hz" };
const int MODE_COUNT = 3;

volatile int currentMode = 0;

// ---------- 中斷與主程式之間共享的變數 ----------
//
// ⚠️ volatile 絕對不能省略！
//
//    volatile 是在告訴編譯器：「這個變數可能被你看不到的程式改掉」。
//    沒有 volatile，編譯器會以為 loop() 裡的 modeChangeRequested 永遠是 false，
//    直接把整個 if 判斷最佳化掉 —— 程式看起來完全正常，但功能就是不動。
//    這是嵌入式最惡名昭彰的隱形錯誤之一。
//
volatile bool modeChangeRequested = false;   // 按鈕 ISR 設定，loop() 清除
volatile bool ledState = false;              // Timer ISR 直接使用

// 按鈕去彈跳（在 ISR 裡用時間比對過濾，這是最輕量的做法）
volatile unsigned long lastButtonInterruptMs = 0;
const unsigned long DEBOUNCE_MS = 200;

// 硬體 Timer 的控制代碼
hw_timer_t *blinkTimer = NULL;

// ============================================================
//  ISR 1：硬體 Timer 中斷
// ============================================================
//
//  IRAM_ATTR 的意思是「把這個函式放進 IRAM（晶片內部 RAM）」。
//  ESP32 的程式平常放在外部 Flash，讀取 Flash 時若發生中斷，
//  ISR 若也在 Flash 裡就會出問題。放進 IRAM 才安全。
//  ESP32 的 ISR 一律要加這個修飾詞。
//
void IRAM_ATTR onBlinkTimer() {
  // ISR 裡只做一件最小的事：反轉 LED。
  // 不呼叫 Serial、不呼叫 delay、不做浮點運算、不配置記憶體。
  ledState = !ledState;
  digitalWrite(LED1_PIN, ledState ? HIGH : LOW);
}

// ============================================================
//  ISR 2：按鈕外部中斷（下降緣觸發）
// ============================================================
//
//  按鈕接 INPUT_PULLUP，按下時電位由 HIGH 掉到 LOW，
//  所以要用 FALLING（下降緣）觸發。
//
void IRAM_ATTR onButtonPress() {
  // 去彈跳：距離上次中斷太近就當作是接點抖動，直接忽略。
  unsigned long now = millis();          // millis() 在 ISR 中可安全使用
  if (now - lastButtonInterruptMs < DEBOUNCE_MS) {
    return;
  }
  lastButtonInterruptMs = now;

  // 只設一個旗標就結束。真正的工作交給 loop()。
  // 為什麼不在這裡直接改 Timer？因為 timerAlarm() 這類 API
  // 不保證可以在 ISR 中安全呼叫，而且 ISR 應該越短越好。
  modeChangeRequested = true;
}

// ============================================================
//  設定硬體 Timer 的週期
// ============================================================
//
//  ⚠️ 這裡是 Arduino core 2.x 與 3.x 唯一不相容的地方。
//     兩個版本的 Timer API 完全不同，所以用 #if 分別處理。
//     編譯器只會編譯其中一段。
//
void setupTimerForMode(int mode) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  // ---------- Arduino core 3.x ----------
  // timerBegin(frequency)：直接指定計數器的頻率（Hz）。
  // 這裡用 1000000 Hz = 1 MHz，代表計數器每 1 微秒加 1，
  // 所以之後的 alarm 值單位就是「微秒」，很直覺。
  // Timer 只建立一次；之後切換模式只改 alarm 值（重複 begin/attach 會註冊失敗）
  if (blinkTimer == NULL) {
    blinkTimer = timerBegin(1000000);                // 1 MHz -> 1 tick = 1 us
    timerAttachInterrupt(blinkTimer, &onBlinkTimer);
  }
  // timerAlarm(timer, 計數目標, 是否自動重載, 重載次數(0=無限))
  timerAlarm(blinkTimer, MODE_INTERVAL_US[mode], true, 0);
  timerWrite(blinkTimer, 0);

#else
  // ---------- Arduino core 2.x ----------
  // timerBegin(timer編號, 除頻值, 是否向上計數)
  // ESP32 的 Timer 時脈來源是 80 MHz(APB clock)。
  // 除以 80 之後 = 1 MHz，同樣是 1 tick = 1 微秒。
  //
  //     80 MHz / 80 = 1 MHz  ->  1 tick = 1 us
  //
  // Timer 只建立一次；之後切換模式只改 alarm 值。
  // 不可重複 timerBegin / timerAttachInterrupt：會出現
  // "timer_isr_callback_add: register interrupt service failed"
  if (blinkTimer == NULL) {
    blinkTimer = timerBegin(0, 80, true);            // Timer 0，除頻 80
    timerAttachInterrupt(blinkTimer, &onBlinkTimer, true);   // true = 邊緣觸發
  }
  timerAlarmWrite(blinkTimer, MODE_INTERVAL_US[mode], true);
  timerWrite(blinkTimer, 0);   // 計數歸零，避免目前計數值已超過新的 alarm 而要等很久
  timerAlarmEnable(blinkTimer);
#endif
}

void setup() {
  Serial.begin(115200);
  delay(1000);

  pinMode(LED1_PIN, OUTPUT);
  pinMode(BTN1_PIN, INPUT_PULLUP);
  digitalWrite(LED1_PIN, LOW);

  // ---------- 註冊 GPIO 外部中斷 ----------
  // digitalPinToInterrupt() 把腳位號碼轉成中斷編號。
  // FALLING = 電位由 HIGH 掉到 LOW 的那一瞬間觸發（也就是「按下」）。
  attachInterrupt(digitalPinToInterrupt(BTN1_PIN), onButtonPress, FALLING);

  // ---------- 啟動硬體 Timer ----------
  setupTimerForMode(currentMode);

  Serial.println();
  Serial.println("LAB2 Basic - Timer interrupt + Button interrupt");
  Serial.print("Arduino core major version: ");
  Serial.println(ESP_ARDUINO_VERSION_MAJOR);
  Serial.print("Mode: ");
  Serial.println(MODE_NAME[currentMode]);
  Serial.println("Press the button to change blink frequency.");
}

void loop() {
  // ============================================================
  //  ISR 只設旗標，真正的工作在這裡做
  // ============================================================
  //
  //  這是「事件驅動」的標準寫法：
  //      中斷發生 -> ISR 設旗標（極快）-> 主程式處理（可以慢）
  //
  if (modeChangeRequested) {
    modeChangeRequested = false;         // 先清旗標，避免重複處理

    currentMode = (currentMode + 1) % MODE_COUNT;
    setupTimerForMode(currentMode);      // 重新設定 Timer 週期

    // Serial.print() 在這裡是安全的（在 ISR 裡就不安全）
    Serial.print("Mode changed -> ");
    Serial.println(MODE_NAME[currentMode]);
  }

  // ============================================================
  //  loop() 現在幾乎沒事做
  // ============================================================
  //
  //  注意：LED 的閃爍完全由硬體 Timer 中斷處理，
  //  跟 loop() 一點關係都沒有。
  //  就算你在這裡放一個 delay(5000)，LED 依然會準時閃爍。
  //  這就是硬體 Timer 相對於 millis() 輪詢的優勢：
  //  時間由硬體保證，不受主程式忙碌程度影響。
  //
  delay(10);
}
