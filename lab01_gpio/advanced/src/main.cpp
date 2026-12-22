/*
 * ============================================================
 *  LAB 1 — GPIO & MCU Fundamentals
 *  Advanced Task：LED 狀態機 + 心跳 (Heartbeat)
 * ============================================================
 *
 *  目標行為：每按一次按鈕，切換到下一個狀態
 *
 *      State 0 -> LED OFF
 *      State 1 -> LED ON
 *      State 2 -> LED BLINK  (每 300ms 切換一次)
 *      (再按一次回到 State 0)
 *
 *  核心觀念：
 *      嵌入式系統會「持續依照當前狀態運作」。
 *      同樣的 loop()，會因為 currentState 不同而做不同的事。
 *
 *  規格額外要求一個「心跳」：不論目前是哪個狀態，Serial 都要每 500ms
 *  印一次遞增訊息，且按鈕在任何狀態下反應都要快。規格沒有寫「不可以用
 *  delay()」，但用了 delay() 就會讓心跳卡頓、快速按鍵漏拍——這是刻意的。
 *
 *  接線（與 Basic 相同）：
 *      GPIO 25 ──[220Ω]──▶|── GND      (LED1)
 *      GPIO  4 ──[Button]── GND        (按鈕)
 *
 *  開發板：ESP32-DevKit (ESP32-WROOM-32)
 * ============================================================
 */

#include <Arduino.h>

// ---------- 腳位定義 ----------
const int LED1_PIN = 25;
const int BTN1_PIN = 4;

// ---------- 狀態定義 ----------
// 用 enum 而不是 0/1/2 這種「魔術數字」，程式才看得懂。
enum LedState {
  STATE_OFF   = 0,   // LED 熄滅
  STATE_ON    = 1,   // LED 恆亮
  STATE_BLINK = 2,   // LED 閃爍
  STATE_COUNT = 3    // 狀態總數，用來讓狀態繞回 0
};

int currentState = STATE_OFF;   // 目前的狀態，開機時為 OFF

// ---------- 按鈕邊緣偵測與去彈跳 ----------
int  lastButtonState   = HIGH;  // 上一次讀到的按鈕電位
int  stableState       = HIGH;  // 去彈跳後確認的按鈕電位
unsigned long lastDebounceTime = 0;
const unsigned long DEBOUNCE_MS = 50;   // 機械接點抖動通常 < 20ms，50ms 很安全

// ---------- BLINK 狀態用的非阻塞計時 ----------
// 注意：這裡「不能」用 delay()，否則 delay 期間按鈕會沒反應。
// 這正是 LAB 2 要深入探討的主題。
unsigned long lastBlinkTime = 0;
const unsigned long BLINK_INTERVAL_MS = 300;
bool blinkLedOn = false;

// ---------- 心跳用的非阻塞計時 ----------
unsigned long lastHeartbeat = 0;
const unsigned long HEARTBEAT_INTERVAL_MS = 500;
int heartbeatCount = 0;

// 印出目前狀態的名稱，方便在 Serial Monitor 觀察
void printState(int state) {
  Serial.print("State ");
  Serial.print(state);
  Serial.print(" -> ");
  switch (state) {
    case STATE_OFF:   Serial.println("LED OFF");   break;
    case STATE_ON:    Serial.println("LED ON");    break;
    case STATE_BLINK: Serial.println("LED BLINK"); break;
  }
}

void setup() {
  Serial.begin(115200);
  delay(1000);

  pinMode(LED1_PIN, OUTPUT);
  pinMode(BTN1_PIN, INPUT_PULLUP);
  digitalWrite(LED1_PIN, LOW);

  Serial.println();
  Serial.println("LAB1 Advanced - LED State Machine");
  Serial.println("Press the button to change state.");
  printState(currentState);
}

void loop() {
  // ============================================================
  //  第一部分：偵測按鈕「按下的那一瞬間」
  // ============================================================
  //
  //  示範程式是看「現在有沒有按著」，狀態機要看「剛剛有沒有按下去」。
  //  差別在於：我們要的是「狀態改變的事件」，不是「持續的狀態」。
  //  如果只判斷 digitalRead()==LOW，按著不放時狀態會每 10ms 跳一次。
  //
  int reading = digitalRead(BTN1_PIN);

  // 只要讀值和上次不同，就重新開始計時（去彈跳的核心作法）
  if (reading != lastButtonState) {
    lastDebounceTime = millis();
  }

  // 讀值穩定超過 DEBOUNCE_MS 之後，才認定這是一次真正的變化
  if ((millis() - lastDebounceTime) > DEBOUNCE_MS && reading != stableState) {
    stableState = reading;
    // HIGH -> LOW 是「按下」的那個邊緣 (falling edge)
    if (stableState == LOW) {
      // ---------- 狀態轉移 ----------
      // 用取餘數讓狀態自動繞回：2 的下一個是 0
      currentState = (currentState + 1) % STATE_COUNT;
      printState(currentState);

      // 進入 BLINK 狀態時重設閃爍計時，讓每次進入都從「亮」開始
      lastBlinkTime = millis();
      blinkLedOn = false;
    }
  }

  lastButtonState = reading;

  // ============================================================
  //  第二部分：依「當前狀態」決定 LED 要做什麼
  // ============================================================
  //
  //  這就是狀態機的精神：loop() 每次都跑同一段程式，
  //  但因為 currentState 不同，實際行為就不同。
  //
  switch (currentState) {

    case STATE_OFF:
      digitalWrite(LED1_PIN, LOW);
      break;

    case STATE_ON:
      digitalWrite(LED1_PIN, HIGH);
      break;

    case STATE_BLINK:
      // 非阻塞閃爍：不用 delay()，改成「檢查時間到了沒」。
      // 這樣按鈕在閃爍期間依然靈敏。
      if (millis() - lastBlinkTime >= BLINK_INTERVAL_MS) {
        lastBlinkTime = millis();
        blinkLedOn = !blinkLedOn;                       // 反轉
        digitalWrite(LED1_PIN, blinkLedOn ? HIGH : LOW);
      }
      break;
  }

  // ============================================================
  //  第三部分：心跳——獨立於狀態機之外，隨時都要準時
  // ============================================================
  //
  //  這段和狀態機、按鈕去彈跳完全無關，卻共用同一個 loop()。
  //  只要上面任何地方用 delay() 卡住，這裡就會遲到。
  //
  if (millis() - lastHeartbeat >= HEARTBEAT_INTERVAL_MS) {
    lastHeartbeat = millis();
    heartbeatCount++;
    Serial.print("Heartbeat: ");
    Serial.println(heartbeatCount);
  }

  // 這裡刻意「不放」delay()。
  // 因為 BLINK 的計時、心跳、按鈕去彈跳都已經由 millis() 處理，
  // loop() 應該保持全速執行，才能最快反應按鍵、準時印心跳。
}
