/*
 * ============================================================
 *  LAB 4 — UART & I2C Communication
 *  Basic Task A：UART 指令介面
 * ============================================================
 *
 *  目標行為：
 *      在 Serial Monitor 打字送出指令，ESP32 收到後回應並執行。
 *
 *      指令          動作
 *      ─────────    ──────────────────────
 *      LED ON       LED 亮
 *      LED OFF      LED 滅
 *      STATUS       回報目前 LED 狀態與開機時間
 *
 *  UART 基本觀念：
 *
 *      ESP32                          PC
 *      ┌──────┐                  ┌──────┐
 *      │  TX  ├──────────────────▶│  RX  │   ESP32 說話，PC 聽
 *      │  RX  │◀──────────────────┤  TX  │   PC 說話，ESP32 聽
 *      │ GND  ├──────────────────┤ GND  │   共同基準電位
 *      └──────┘                  └──────┘
 *
 *      · TX (Transmit) 傳送、RX (Receive) 接收，兩條線必須「交叉」接
 *      · 沒有時脈線 -> 非同步 (Asynchronous)
 *      · 雙方必須事先講好速度，這就是 Baud rate（本課程用 115200 bps）
 *      · 鮑率不一致 = 收到亂碼
 *
 *      本 LAB 的 UART 走的是開發板上的 USB 轉序列埠晶片，
 *      所以不需要接任何線，插著 USB 就是一條 UART。
 *
 *  接線：
 *      GPIO 25 ──[220Ω]──▶|── GND      (LED1)
 *
 *  ⚠️ Serial Monitor 設定：
 *      送出指令前，請把行結尾設為 "Newline"（PlatformIO 預設即可）。
 *
 *  開發板：ESP32-DevKit (ESP32-WROOM-32)
 * ============================================================
 */

#include <Arduino.h>

// ---------- 腳位定義 ----------
const int LED1_PIN = 25;

// ---------- LED 狀態 ----------
bool ledIsOn = false;

// ---------- 指令緩衝區 ----------
// 用固定大小的字元陣列，而不是 String。
// 在 MCU 上 String 會反覆配置/釋放記憶體，長時間執行容易造成記憶體碎片。
// 這是嵌入式的常見做法。
const int CMD_BUFFER_SIZE = 32;
char cmdBuffer[CMD_BUFFER_SIZE];
int  cmdLength = 0;

// 把字串轉成大寫，讓指令不分大小寫（led on 和 LED ON 都能用）
void toUpperCaseInPlace(char *s) {
  for (int i = 0; s[i] != '\0'; i++) {
    s[i] = toupper(s[i]);
  }
}

// ============================================================
//  指令解析器
// ============================================================
//
//  刻意保持簡單：用 strcmp() 逐一比對。
//  不做 tokenizer、不做狀態機、不做 shell。
//  指令只有三個，if-else 就是最清楚的寫法。
//
void executeCommand(char *cmd) {
  toUpperCaseInPlace(cmd);

  if (strcmp(cmd, "LED ON") == 0) {
    ledIsOn = true;
    digitalWrite(LED1_PIN, HIGH);
    Serial.println("OK: LED is now ON");

  } else if (strcmp(cmd, "LED OFF") == 0) {
    ledIsOn = false;
    digitalWrite(LED1_PIN, LOW);
    Serial.println("OK: LED is now OFF");

  } else if (strcmp(cmd, "STATUS") == 0) {
    Serial.println("--- STATUS ---");
    Serial.print("LED    : ");
    Serial.println(ledIsOn ? "ON" : "OFF");
    Serial.print("Uptime : ");
    Serial.print(millis() / 1000);
    Serial.println(" s");
    Serial.println("--------------");

  } else if (strcmp(cmd, "HELP") == 0) {
    Serial.println("Commands: LED ON | LED OFF | STATUS | HELP");

  } else {
    // 收到不認識的指令要「明確回報」，不要靜靜地忽略。
    // 沉默的失敗是最難除錯的失敗。
    Serial.print("ERROR: unknown command '");
    Serial.print(cmd);
    Serial.println("'  (type HELP)");
  }
}

void setup() {
  Serial.begin(115200);      // 115200 bps，必須與 Serial Monitor 一致
  delay(1000);

  pinMode(LED1_PIN, OUTPUT);
  digitalWrite(LED1_PIN, LOW);

  Serial.println();
  Serial.println("LAB4 Basic A - UART command interface");
  Serial.println("Type a command and press Enter.");
  Serial.println("Commands: LED ON | LED OFF | STATUS | HELP");
  Serial.print("> ");
}

void loop() {
  // ============================================================
  //  一次讀一個字元，遇到換行才處理整行
  // ============================================================
  //
  //  Serial.available() 回傳「接收緩衝區裡有幾個位元組還沒讀」。
  //  UART 是一個字元一個字元進來的，所以要自己把它們拼成一行。
  //
  while (Serial.available() > 0) {
    char c = Serial.read();

    if (c == '\n' || c == '\r') {
      // 收到行結尾 -> 這一行結束了
      if (cmdLength > 0) {
        cmdBuffer[cmdLength] = '\0';    // C 字串必須以 '\0' 結尾
        Serial.println(cmdBuffer);      // 回顯 (echo) 使用者輸入的內容
        executeCommand(cmdBuffer);
        cmdLength = 0;                  // 清空緩衝區，準備收下一行
        Serial.print("> ");
      }

    } else if (cmdLength < CMD_BUFFER_SIZE - 1) {
      // 還有空間就存起來
      // ⚠️ 這個邊界檢查不能省略：
      //    沒有它的話，使用者輸入超過 32 個字元就會寫出陣列範圍，
      //    覆蓋掉相鄰的記憶體，造成難以追查的當機。
      cmdBuffer[cmdLength] = c;
      cmdLength++;

    } else {
      // 緩衝區滿了：丟棄這一行並明確告知
      Serial.println();
      Serial.println("ERROR: command too long");
      cmdLength = 0;
      Serial.print("> ");
    }
  }
}
