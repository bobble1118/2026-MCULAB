/*
 * ============================================================
 *  LAB 3 — ADC & PWM
 *  Advanced Task：自動調光夜燈 (Auto-dimming night light)
 * ============================================================
 *
 *  完整訊號鏈（閉迴路自動控制）：
 *
 *      環境光線（物理量）
 *            ↓
 *      光敏電阻 + 10kΩ 分壓  ->  電壓
 *            ↓
 *          ADC            類比 -> 數位，0 ~ 4095
 *            ↓
 *      反向映射 (Inverting) 越暗 -> duty 越大
 *            ↓
 *      可變電阻校正        調整整體亮度上限
 *            ↓
 *          PWM            產生對應 duty cycle 的方波
 *            ↓
 *          LED            環境越暗，燈越亮
 *
 *  和 Basic 最大的差別：
 *      Basic 是「人轉旋鈕、機器反應」。
 *      Advanced 是「機器自己量測環境、自己決定輸出」——
 *      這是真正的自動控制系統。
 *
 *  ⚠️ 為什麼需要「校正」？
 *
 *      每顆 LDR 的電阻特性都不同，每間教室的光線也不同。
 *      你在自己座位量到的「最暗」和「最亮」讀值，
 *      和隔壁組、和老師示範用的那顆，都不會一樣。
 *
 *      所以本程式有兩層校正：
 *        1. LDR_DARK / LDR_BRIGHT 常數 -> 請填入你「自己量到」的值
 *        2. 可變電阻 -> 現場即時微調整體亮度上限
 *
 *      這就是真實硬體與課本公式的差距：紙上的模型不會告訴你要校正。
 *
 *  Duty Cycle 公式：
 *
 *      Duty Cycle = T_ON / T × 100%
 *
 *      例：5 kHz PWM -> T = 200 us
 *          duty = 127/255 ≈ 50%  ->  T_ON ≈ 100 us
 *
 *  接線：
 *      GPIO 27 ──[220Ω]──▶|── GND      (LED3，PWM 用)
 *
 *      光敏電阻分壓電路：
 *          3V3 ──[ LDR ]──┬── GPIO 35
 *                         │
 *                         └──[ 10kΩ ]── GND
 *
 *      可變電阻（靈敏度校正）：
 *          左腳 ── 3V3 ｜ 中間腳 ── GPIO 34 ｜ 右腳 ── GND
 *
 *  開發板：ESP32-DevKit (ESP32-WROOM-32)
 * ============================================================
 */

#include <Arduino.h>

// ---------- 腳位定義 ----------
const int LED_PWM_PIN = 27;
const int LDR_PIN     = 35;   // 光敏電阻（環境光）
const int POT_PIN     = 34;   // 可變電阻（亮度上限校正）

// ---------- PWM 參數 ----------
const int PWM_FREQ     = 5000;
const int PWM_RES_BITS = 8;
const int PWM_MAX_DUTY = 255;
const int PWM_CHANNEL  = 0;

const int ADC_MAX = 4095;   // 12-bit ADC 的最大讀值

#if ESP_ARDUINO_VERSION_MAJOR >= 3
  #define PWM_TARGET  LED_PWM_PIN
#else
  #define PWM_TARGET  PWM_CHANNEL
#endif

// ============================================================
//  ★ 校正常數 —— 請填入「你自己」在 Basic 階段量到的值
// ============================================================
//
//  怎麼量：
//      LDR_DARK   = 用手完全蓋住光敏電阻時的 ADC 讀值
//      LDR_BRIGHT = 用手機手電筒直射光敏電阻時的 ADC 讀值
//
//  下面是常見的參考值，但「幾乎一定和你的不一樣」，請務必自己量。
//  若不校正，LED 會出現「完全不亮」或「一直全亮」的現象。
//
const int LDR_DARK   = 0;    // ← 改成你量到的「最暗」讀值
const int LDR_BRIGHT = 2400;   // ← 改成你量到的「最亮」讀值

// ---------- ADC 平滑化 ----------
// ESP32 的 ADC 本身有雜訊，單次讀值會上下跳動 ±20~50。
// 直接拿去控制亮度，LED 會有肉眼可見的細微抖動。
// 取多次平均是最簡單有效的做法。
const int ADC_SAMPLES = 16;

int readAveraged(int pin) {
  long sum = 0;                    // ⚠️ 用 long：16 × 4095 = 65520，接近 int 上限
  for (int i = 0; i < ADC_SAMPLES; i++) {
    sum += analogRead(pin);
  }
  return (int)(sum / ADC_SAMPLES);
}

// ---------- 非阻塞計時（Serial 輸出用）----------
unsigned long lastPrintMs = 0;
const unsigned long PRINT_INTERVAL_MS = 300;
int lastPrintedDuty = -1;

void setup() {
  Serial.begin(115200);
  delay(1000);

  analogReadResolution(12);
  analogSetAttenuation(ADC_11db);

#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcAttach(LED_PWM_PIN, PWM_FREQ, PWM_RES_BITS);
#else
  ledcSetup(PWM_CHANNEL, PWM_FREQ, PWM_RES_BITS);
  ledcAttachPin(LED_PWM_PIN, PWM_CHANNEL);
#endif

  ledcWrite(PWM_TARGET, 0);

  Serial.println();
  Serial.println("LAB2 Advanced - Auto-dimming night light");
  Serial.print("Calibration: LDR_DARK = ");
  Serial.print(LDR_DARK);
  Serial.print(", LDR_BRIGHT = ");
  Serial.println(LDR_BRIGHT);
  Serial.println();
}

void loop() {
  // ---------- 1. 讀取兩個類比輸入 ----------
  int ldrValue = readAveraged(LDR_PIN);   // 環境光
  int potValue = readAveraged(POT_PIN);   // 亮度上限校正

  // ---------- 2. 反向映射：越暗 -> duty 越大 ----------
  //
  //  注意來源範圍用的是「你量到的」LDR_DARK / LDR_BRIGHT，
  //  不是 0 ~ 4095。因為 LDR 在真實環境中根本走不到那兩個極端，
  //  用 0~4095 會讓亮度只在很小的區間內變化。
  //
  //  目標範圍是 PWM_MAX_DUTY -> 0（反過來寫），這就完成了反向：
  //      光線暗 (接近 LDR_DARK)   -> duty 接近 PWM_MAX_DUTY  -> LED 亮
  //      光線亮 (接近 LDR_BRIGHT) -> duty 接近 0             -> LED 暗
  //
  int duty = map(ldrValue, LDR_DARK, LDR_BRIGHT, PWM_MAX_DUTY, 0);

  // 校正值可能讓 map() 算出超出範圍的結果（例如環境比你校正時更暗），
  // constrain() 確保寫入 PWM 的一定是合法值。
  duty = constrain(duty, 0, PWM_MAX_DUTY);

  // ---------- 3. 用可變電阻調整整體亮度上限 ----------
  //
  //  先乘後除，避免整數除法先變成 0。
  //  旋鈕轉到底 -> duty 全部變 0（等於關燈）
  //  旋鈕轉到頂 -> duty 維持原值（全功率）
  //
  duty = duty * potValue / ADC_MAX;

  // ---------- 4. 輸出 PWM ----------
  ledcWrite(PWM_TARGET, duty);

  // ---------- 5. 回報（只在數值明顯改變時印，避免洗版）----------
  unsigned long now = millis();
  if (now - lastPrintMs >= PRINT_INTERVAL_MS) {
    lastPrintMs = now;

    // 只有 duty 改變超過 2 才印，過濾掉 ADC 雜訊造成的抖動
    if (abs(duty - lastPrintedDuty) > 2) {
      lastPrintedDuty = duty;

      int percent = duty * 100 / PWM_MAX_DUTY;

      Serial.print("LDR = ");
      Serial.print(ldrValue);
      Serial.print("\t POT = ");
      Serial.print(potValue);
      Serial.print("\t duty = ");
      Serial.print(duty);
      Serial.print(" / ");
      Serial.print(PWM_MAX_DUTY);
      Serial.print("\t = ");
      Serial.print(percent);
      Serial.println(" %");
    }
  }

  // 這裡不需要 delay()：readAveraged() 讀兩次 ×16 筆 ADC
  // 本身就花掉約 2~4 ms，更新率已經遠高於人眼所需。
}
