/*
 * LAB 4 Advanced — ISR 效能挑戰（參考解答，簡化版）
 *
 *  Timer 0：LED1 1 Hz 閃爍（沿用 Basic）
 *  Timer 1：20 kHz 取樣一筆，存進 1024 筆視窗；目標是得到視窗平均值
 *
 *  ISR_DOES_ALL = 1 ：直覺寫法，每筆樣本都在 ISR 裡重算整個視窗（陷阱版）
 *  ISR_DOES_ALL = 0 ：ISR 只存樣本，loop() 每秒算一次平均（正解版）
 *
 *  ⚠ 未在實機量測過。若 20 kHz 下陷阱版沒有明顯變慢，調大 WINDOW。
 *  接線：GPIO25 → 220Ω → LED1 → GND
 */
#include <Arduino.h>

#define ISR_DOES_ALL 1          // 1 = 陷阱版；0 = 正解版

const int LED1_PIN = 25;
const int WINDOW = 1024;        // 須為 2 的次方；越大 ISR 越重
const uint32_t SAMPLE_US = 50;  // 取樣週期 50 µs = 20 kHz
uint16_t win[WINDOW];

volatile bool ledState = false;
volatile uint32_t gSum = 0;
volatile uint32_t isrCount = 0, isrCycles = 0;

hw_timer_t *ledTimer, *sampleTimer;

// 假感測器：LFSR 偽隨機 10 bit，不需外接硬體
static inline uint16_t IRAM_ATTR nextSample() {
  static uint32_t lfsr = 0xACE1u;
  lfsr = (lfsr >> 1) ^ (-(lfsr & 1u) & 0xD0000001u);
  return lfsr & 0x3FF;
}

void IRAM_ATTR onLedTimer() {
  ledState = !ledState;
  digitalWrite(LED1_PIN, ledState);
}

void IRAM_ATTR onSampleTimer() {
  uint32_t t0 = xthal_get_ccount();
  static int idx = 0;
  win[idx] = nextSample();                 // 只存一筆：O(1)
  idx = (idx + 1) & (WINDOW - 1);
#if ISR_DOES_ALL
  uint32_t s = 0;                          // 陷阱：每筆都重算整個視窗，O(WINDOW)
  for (int i = 0; i < WINDOW; i++) s += win[i];
  gSum = s;
#endif
  isrCount++;
  isrCycles += xthal_get_ccount() - t0;
}

void setup() {
  Serial.begin(115200);
  pinMode(LED1_PIN, OUTPUT);
  ledTimer = timerBegin(0, 80, true);
  timerAttachInterrupt(ledTimer, &onLedTimer, true);
  timerAlarmWrite(ledTimer, 500000, true);
  timerAlarmEnable(ledTimer);
  sampleTimer = timerBegin(1, 80, true);
  timerAttachInterrupt(sampleTimer, &onSampleTimer, true);
  timerAlarmWrite(sampleTimer, SAMPLE_US, true);
  timerAlarmEnable(sampleTimer);
  Serial.printf("LAB4 Advanced - WINDOW=%d\n", WINDOW);
}

void loop() {
  static uint32_t loopCount = 0, lastMs = 0, lastN = 0, lastCyc = 0;
  loopCount++;
  if (millis() - lastMs >= 1000) {
    lastMs += 1000;
    noInterrupts(); uint32_t n = isrCount, cyc = isrCycles; interrupts();
#if !ISR_DOES_ALL
    uint32_t s = 0;                        // 正解：每秒只算一次
    for (int i = 0; i < WINDOW; i++) s += win[i];
    gSum = s;
#endif
    float isrUs = (cyc - lastCyc) / (float)getCpuFrequencyMhz();  // 這 1 秒內 ISR 總耗時
    float avg = n - lastN ? isrUs / (n - lastN) : 0.0f;
    float pred = avg / SAMPLE_US * 100;    // 第 11 頁公式：ISR 耗時 × 20 kHz
    float meas = isrUs / 1e6f * 100;       // 實測：ISR 總耗時 ÷ 1 秒
    Serial.printf("isr_avg=%.1fus loop/s=%lu mean=%.1f load_pred=%.1f%% load_meas=%.1f%%\n",
                  avg, (unsigned long)loopCount, gSum / (float)WINDOW, pred, meas);
    loopCount = 0; lastN = n; lastCyc = cyc;
  }
}
