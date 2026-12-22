/*
 * ============================================================
 *  LAB 5 — FreeRTOS Fundamentals
 *  Advanced Task：Task 優先權與排程器行為
 * ============================================================
 *
 *  目標：觀察「優先權」如何影響排程器的決策。
 *
 *  實驗設計：
 *      建立兩個「會忙碌一段時間」的 Task，
 *      看看誰能搶到 CPU。
 *
 *      TaskA -> Priority 1 （低）
 *      TaskB -> Priority 3 （高）
 *
 *  ⚠️ 最重要的觀念：這是「搶佔式 (Preemptive)」排程
 *
 *      只要有更高優先權的 Task 變成 Ready，
 *      排程器會「立刻」把 CPU 從低優先權 Task 手上搶走。
 *      不需要低優先權 Task 同意，也不會等它跑完。
 *
 *  ⚠️ 雙核心的陷阱（本 LAB 最容易誤解的地方）
 *
 *      ESP32 有「兩顆」核心。
 *      如果 TaskA 和 TaskB 跑在不同核心上，它們是「真的同時」執行，
 *      優先權高的完全不會壓制優先權低的 —— 因為根本不需要搶。
 *
 *      所以要觀察優先權效果，「必須把兩個 Task 釘在同一顆核心」。
 *      本程式用 EXPERIMENT_CORE 控制，預設兩個都釘在 Core 1。
 *
 *      把 TASK_B_CORE 改成 0，再跑一次，比較兩者的差異
 *      —— 這是本次實驗最重要的觀察。
 *
 *  接線（沿用前面的 LAB）：
 *      GPIO 25 ──[220Ω]──▶|── GND      (LED1，由 TaskB 控制)
 *      GPIO 26 ──[220Ω]──▶|── GND      (LED2，由 TaskA 控制)
 *
 *  開發板：ESP32-DevKit (ESP32-WROOM-32)
 * ============================================================
 */

#include <Arduino.h>

// ---------- 腳位定義 ----------
const int LED_A_PIN = 26;   // TaskA（低優先權）
const int LED_B_PIN = 25;   // TaskB（高優先權）

// ---------- 實驗參數（學生要修改的就是這裡）----------
const int TASK_A_PRIORITY = 1;   // 低
const int TASK_B_PRIORITY = 3;   // 高

const int TASK_A_CORE = 1;
const int TASK_B_CORE = 0;       // ← 改成 0 觀察雙核心的差異！

// 每個 Task 每輪要「忙碌」多久（毫秒）
const unsigned long BUSY_WORK_MS = 300;

// 統計每個 Task 完成了幾輪
volatile unsigned long taskACycles = 0;
volatile unsigned long taskBCycles = 0;

// ============================================================
//  刻意佔用 CPU 的忙碌迴圈
// ============================================================
//
//  ⚠️ 注意：這裡「故意」不呼叫 vTaskDelay()。
//     這是一段真正吃 CPU 的工作，不會主動讓出 CPU。
//     這樣才能看出「搶佔」的效果。
//
//     正常的程式不應該這樣寫，這只是為了做實驗。
//
void busyWork(unsigned long durationMs) {
  unsigned long start = millis();
  volatile long dummy = 0;          // volatile 避免被編譯器最佳化掉
  while (millis() - start < durationMs) {
    dummy++;
  }
}

// ============================================================
//  Task A：低優先權
// ============================================================
void taskA(void *parameter) {
  while (1) {
    digitalWrite(LED_A_PIN, HIGH);

    unsigned long start = millis();
    busyWork(BUSY_WORK_MS);
    unsigned long elapsed = millis() - start;

    digitalWrite(LED_A_PIN, LOW);
    taskACycles++;

    // 印出「實際花了多久」。
    // 如果被高優先權 Task 搶走 CPU，這個數字會明顯大於 BUSY_WORK_MS。
    Serial.print("  TaskA (prio ");
    Serial.print(TASK_A_PRIORITY);
    Serial.print(", core ");
    Serial.print(xPortGetCoreID());
    Serial.print(") cycle ");
    Serial.print(taskACycles);
    Serial.print(" took ");
    Serial.print(elapsed);
    Serial.println(" ms");

    // 做完一輪讓出 CPU，否則低優先權 Task 會餓死其他人並觸發看門狗
    vTaskDelay(pdMS_TO_TICKS(100));
  }
}

// ============================================================
//  Task B：高優先權
// ============================================================
void taskB(void *parameter) {
  while (1) {
    digitalWrite(LED_B_PIN, HIGH);

    unsigned long start = millis();
    busyWork(BUSY_WORK_MS);
    unsigned long elapsed = millis() - start;

    digitalWrite(LED_B_PIN, LOW);
    taskBCycles++;

    Serial.print("TaskB (prio ");
    Serial.print(TASK_B_PRIORITY);
    Serial.print(", core ");
    Serial.print(xPortGetCoreID());
    Serial.print(") cycle ");
    Serial.print(taskBCycles);
    Serial.print(" took ");
    Serial.print(elapsed);
    Serial.println(" ms");

    vTaskDelay(pdMS_TO_TICKS(100));
  }
}

void setup() {
  Serial.begin(115200);
  delay(1000);

  pinMode(LED_A_PIN, OUTPUT);
  pinMode(LED_B_PIN, OUTPUT);
  digitalWrite(LED_A_PIN, LOW);
  digitalWrite(LED_B_PIN, LOW);

  Serial.println();
  Serial.println("LAB5 Advanced - Task priority and the scheduler");
  Serial.println("=============================================");
  Serial.print("TaskA: priority ");
  Serial.print(TASK_A_PRIORITY);
  Serial.print(", pinned to core ");
  Serial.println(TASK_A_CORE);
  Serial.print("TaskB: priority ");
  Serial.print(TASK_B_PRIORITY);
  Serial.print(", pinned to core ");
  Serial.println(TASK_B_CORE);

  if (TASK_A_CORE == TASK_B_CORE) {
    Serial.println("-> Same core: they must COMPETE for the CPU.");
    Serial.println("   Expect TaskB to dominate.");
  } else {
    Serial.println("-> Different cores: they run truly in PARALLEL.");
    Serial.println("   Priority has almost no visible effect!");
  }
  Serial.println("=============================================");
  Serial.println();

  xTaskCreatePinnedToCore(taskA, "TaskA", 4096, NULL,
                          TASK_A_PRIORITY, NULL, TASK_A_CORE);
  xTaskCreatePinnedToCore(taskB, "TaskB", 4096, NULL,
                          TASK_B_PRIORITY, NULL, TASK_B_CORE);
}

void loop() {
  // 每 5 秒統計一次，比較兩個 Task 各完成幾輪
  vTaskDelay(pdMS_TO_TICKS(5000));

  Serial.println();
  Serial.println("--------- 5 second summary ---------");
  Serial.print("TaskA (low  priority) cycles: ");
  Serial.println(taskACycles);
  Serial.print("TaskB (high priority) cycles: ");
  Serial.println(taskBCycles);
  Serial.println("------------------------------------");
  Serial.println();
}
