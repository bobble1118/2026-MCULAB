/*
 * ============================================================
 *  LAB 3 — ADC & PWM
 *  Basic Task A：用 ADC 讀光敏電阻（LDR）與可變電阻
 *  Basic Task B：用 PWM 控制 LED 亮度（五個固定階段）
 * ============================================================
 *
 *  本程式同時示範兩件事，方便對照觀察：
 *
 *      Task A：每 500 ms 印出「光敏電阻」與「可變電阻」的 ADC 讀值
 *      Task B：每 2 秒自動切換一次 LED 亮度
 *              0% -> 25% -> 50% -> 75% -> 100% -> 0% ...
 *
 *  ⚠️ 注意：Basic 階段三者是「各做各的」，
 *     感測器還不會影響 LED。把它們串起來是 Advanced 的任務。
 *
 *  為什麼同時讀兩個類比訊號？
 *
 *      可變電阻 = 你「用手轉」出來的電壓      -> 人為輸入
 *      光敏電阻 = 環境「光線」造成的電壓      -> 真實物理量
 *
 *      兩者對 MCU 來說完全一樣，都只是「一個 0~3.3V 的電壓」。
 *      這正是類比感測的本質：把物理量變成電壓，再讓 ADC 量化。
 *
 *  ESP32 ADC 的實際行為（重要）：
 *      · 預設解析度 12-bit  ->  讀值範圍 0 ~ 4095
 *      · 預設衰減 ADC_11db  ->  可量測約 0 ~ 3.1 V
 *      · ADC 有明顯「非線性」，接近 0V 與滿刻度時誤差較大
 *      · 需要準確電壓時，用 analogReadMilliVolts()（會套用晶片校正值）
 *
 *  接線：
 *      GPIO 27 ──[220Ω]──▶|── GND      (LED3，PWM 用)
 *
 *      光敏電阻分壓電路（★ 本次新增，要自己接）：
 *          3V3 ──[ LDR ]──┬── GPIO 35
 *                         │
 *                         └──[ 10kΩ ]── GND
 *
 *      可變電阻（沿用）：
 *          左腳 ── 3V3 ｜ 中間腳 ── GPIO 34 ｜ 右腳 ── GND
 *
 *  開發板：ESP32-DevKit (ESP32-WROOM-32)
 * ============================================================
 */

#include <Arduino.h>

// ---------- 腳位定義 ----------
const int LED_PWM_PIN = 27;   // PWM 輸出（LEDC）
const int LDR_PIN     = 35;   // ADC1_CH7，光敏電阻（僅輸入腳）
const int POT_PIN     = 34;   // ADC1_CH6，可變電阻（僅輸入腳）

// ---------- PWM 參數 ----------
const int PWM_FREQ    = 5000;   // 5 kHz。高於人眼閃爍感知，看起來是穩定的亮度
const int PWM_RES_BITS = 8;     // 8-bit 解析度 -> duty 值範圍 0 ~ 255
const int PWM_MAX_DUTY = 255;   // (1 << 8) - 1
const int PWM_CHANNEL  = 0;     // 只有 Arduino core 2.x 需要指定通道

// ⚠️ core 2.x 與 3.x 的 ledcWrite() 第一個參數意義不同：
//      core 3.x -> 傳「腳位」
//      core 2.x -> 傳「通道編號」
//    用一個 #define 統一，讓下面的程式碼保持乾淨。
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  #define PWM_TARGET  LED_PWM_PIN
#else
  #define PWM_TARGET  PWM_CHANNEL
#endif

// ---------- Task B：五個亮度階段 ----------
const int BRIGHTNESS_PERCENT[5] = { 0, 25, 50, 75, 100 };
const int BRIGHTNESS_COUNT = 5;
int brightnessIndex = 0;

// ---------- 記錄觀察到的 LDR 極值 ----------
// 每顆 LDR 的特性、每間教室的光線都不一樣，
// 所以「你自己的」最亮/最暗讀值必須實際量出來。
// Advanced 會用到這兩個數字，請在 Basic 階段就記錄下來。
int ldrMinSeen = 4095;
int ldrMaxSeen = 0;

// ---------- 非阻塞計時（沿用 LAB 1 Advanced 學到的做法）----------
unsigned long lastAdcPrintMs   = 0;
unsigned long lastBrightnessMs = 0;
const unsigned long ADC_PRINT_INTERVAL_MS   = 500;
const unsigned long BRIGHTNESS_INTERVAL_MS  = 2000;

void setup() {
  Serial.begin(115200);
  delay(1000);

  // ---------- 設定 ADC ----------
  // 這兩行其實是「預設值」，明確寫出來是為了讓你知道有這些設定存在。
  analogReadResolution(12);              // 12-bit -> 0 ~ 4095
  analogSetAttenuation(ADC_11db);        // 衰減 11dB -> 可量測約 0 ~ 3.1 V

  // ---------- 設定 PWM (LEDC) ----------
  // ⚠️ Arduino core 2.x 與 3.x 的 LEDC API 不相容，用 #if 分別處理。
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  // core 3.x：一行搞定，自動配置通道
  ledcAttach(LED_PWM_PIN, PWM_FREQ, PWM_RES_BITS);
#else
  // core 2.x：先設定通道，再把通道接到腳位
  ledcSetup(PWM_CHANNEL, PWM_FREQ, PWM_RES_BITS);
  ledcAttachPin(LED_PWM_PIN, PWM_CHANNEL);
#endif

  ledcWrite(PWM_TARGET, 0);   // 開機時 LED 全暗

  Serial.println();
  Serial.println("LAB2 Basic - LDR / potentiometer ADC + PWM brightness");
  Serial.println("Task A: cover the LDR with your hand, or shine a light on it.");
  Serial.println("Task B: LED brightness steps every 2 seconds.");
  Serial.println();
}

void loop() {
  unsigned long now = millis();

  // ============================================================
  //  Task A：讀兩個類比輸入並印出
  // ============================================================
  if (now - lastAdcPrintMs >= ADC_PRINT_INTERVAL_MS) {
    lastAdcPrintMs = now;

    // analogRead() 回傳 0 ~ 4095 的整數（12-bit）
    int ldrValue = analogRead(LDR_PIN);
    int potValue = analogRead(POT_PIN);

    // 追蹤你實際量到的極值 —— Advanced 校正時會用到
    if (ldrValue < ldrMinSeen) ldrMinSeen = ldrValue;
    if (ldrValue > ldrMaxSeen) ldrMaxSeen = ldrValue;

    // 換算成電壓的「理論值」：
    //     電壓 = 讀值 / 4095 × 3.3 V
    // 這只是線性換算，沒有考慮 ESP32 ADC 的非線性誤差。
    float ldrVoltageSimple = ldrValue * 3.3f / 4095.0f;

    // analogReadMilliVolts() 會使用晶片出廠時燒錄的校正參數，
    // 比上面的線性換算準確得多。比較兩者的差異是很好的觀察點。
    uint32_t ldrVoltageCalibratedMv = analogReadMilliVolts(LDR_PIN);

    Serial.print("LDR = ");
    Serial.print(ldrValue);
    Serial.print("\t simple = ");
    Serial.print(ldrVoltageSimple, 3);
    Serial.print(" V\t calibrated = ");
    Serial.print(ldrVoltageCalibratedMv / 1000.0f, 3);
    Serial.print(" V\t | POT = ");
    Serial.print(potValue);
    Serial.print("\t | LDR seen min/max = ");
    Serial.print(ldrMinSeen);
    Serial.print(" / ");
    Serial.println(ldrMaxSeen);
  }

  // ============================================================
  //  Task B：每 2 秒切換一個亮度階段
  // ============================================================
  if (now - lastBrightnessMs >= BRIGHTNESS_INTERVAL_MS) {
    lastBrightnessMs = now;

    int percent = BRIGHTNESS_PERCENT[brightnessIndex];

    // 把百分比換算成 duty 值：
    //     duty = 百分比 / 100 × 最大值
    //     例如 50% -> 50 / 100 × 255 = 127
    int duty = percent * PWM_MAX_DUTY / 100;

    ledcWrite(PWM_TARGET, duty);

    Serial.print(">>> Brightness = ");
    Serial.print(percent);
    Serial.print("%  (duty = ");
    Serial.print(duty);
    Serial.print(" / ");
    Serial.print(PWM_MAX_DUTY);
    Serial.println(")");

    brightnessIndex = (brightnessIndex + 1) % BRIGHTNESS_COUNT;
  }
}
