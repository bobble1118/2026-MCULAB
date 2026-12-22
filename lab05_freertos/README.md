# LAB 5 — FreeRTOS 基礎｜設計文檔（助教用）

> 依據：`LAB05-FreeRTOS.pptx`、`basic/`、`advanced/`。
> 本課核心問題：**一顆 MCU 如何同時做很多事並保證即時性？**

## 1. LAB 設計

### 1.1 教學目標

| 觀念 | 學生要能做到 |
|---|---|
| `loop()` 設計的困境 | 說出多件事擠在一起的問題 |
| RTOS 與「即時」 | 即時 = 可預測、期限內完成，不是越快越好 |
| Task、Scheduler、Context switch | 寫出合格的 Task 函式並建立 |
| Stack size | 知道 ESP32 單位是 byte、用 high water mark 檢查 |
| 三種狀態、Tick、`vTaskDelay` | 解釋 Blocked 不耗 CPU |
| 優先權、搶佔、雙核心 | 設計實驗觀察並解釋差異 |

授課順序（簡報）：回顧 LAB 3 的 loop → 困境 → RTOS → Bare-metal vs FreeRTOS → Task → Arduino 與 FreeRTOS → 開機流程 → Task 寫法 → 建立 Task → Stack → 狀態 → `vTaskDelay` → Tick → 排程規則 → 搶佔 → 雙核心 → 常見錯誤 → 實作。

### 1.2 硬體

```text
GPIO 25 ──[220Ω]── LED1 ── GND
GPIO 26 ──[220Ω]── LED2 ── GND   （Advanced）
GPIO 34 ── 可變電阻中間腳
```

本 LAB 不用 BME280，避免感測器故障卡住 RTOS 主題。

### 1.3 任務規格

- **Basic**：`LEDTask` 500 ms 反轉 LED1、`SensorTask` 100 ms 讀 ADC、`UARTTask` 1000 ms 印時間戳與感測值；三個都用 `xTaskCreatePinnedToCore()` 釘 Core 1，週期用 `vTaskDelay(pdMS_TO_TICKS())`；`loop()` 也要有 `vTaskDelay()`；印 `uxTaskGetStackHighWaterMark(NULL)`。
- **Advanced**：TaskA（優先權 1，LED2）與 TaskB（優先權 3，LED1）每輪各做約 300 ms `busyWork`；每 5 秒統計完成輪數。
  - 實驗 1：兩個都在 Core 1。
  - 實驗 2：TaskB 改到 Core 0。
  - 兩次都記錄數據並解釋差異。

### 1.4 參考程式架構

三個獨立無窮迴圈的 Task；共用資料是 `volatile int latestSensorValue`（LAB 6 改用 Queue）。Advanced 的 `busyWork()` 用 `millis()` 空轉，每輪結束 `vTaskDelay(100 ms)`。

## 2. 評分標準

| 項目 | 占比 | 說明 |
|---|---:|---|
| Basic | 50% | 現場 demo |
| Advanced | 25% | 現場 demo + 兩組數據 |
| 實驗報告 | 25% | Ecourse2，**12/13 23:59** 截止，遲交 0 分 |

當天 demo 未通過：可在指定時間補測一次，該部分分數 8 折。

> 簡報只定大項占比，下面的細項配分是建議值。
> 簡報備忘稿寫截止日 11/20，與投影片的 12/13 不一致；以投影片與公告為準。

### 2.1 Basic 評判標準（50 分）

| 檢查項目 | 怎麼測 | 配分 |
|---|---|---:|
| 三個 Task 正確建立並釘 Core 1 | 看 `xTaskCreatePinnedToCore` | 15 |
| LED 500 ms 反轉 | 目視約 1 Hz | 8 |
| ADC 100 ms 讀取、UART 1000 ms 印出 | 時間戳間隔約 1000 ms；轉旋鈕數值變化 | 12 |
| 週期用 `vTaskDelay(pdMS_TO_TICKS())`，`loop()` 也有 | 看程式 | 8 |
| 印出 stack high water mark | 看 Serial，能解釋數字意義 | 7 |

整支程式仍是一個 `loop()` 加 `millis()` 的寫法：即使行為正確，也不算通過。

### 2.2 Advanced 評判標準（25 分）

| 檢查項目 | 通過條件 | 配分 |
|---|---|---:|
| 兩個 Task 依規格建立 | 優先權 1 / 3、各自控制 LED、用 `busyWork` | 7 |
| 實驗 1 數據 | 同在 Core 1，TaskB 輪數明顯多於 TaskA | 6 |
| 實驗 2 數據 | TaskB 在 Core 0，兩者輪數接近 | 6 |
| 能解釋差異 | 優先權只在同一核心的 Ready Task 間比較 | 6 |

### 2.3 實驗報告（25%）

先打 0–100 分再乘 25%。必備〈實驗過程與討論〉、〈實驗方法與紀錄〉、〈心得〉三段，**缺一段扣 10 分，最低 75**；區間 75–95，一般約 80，寫得認真可到 95。需含兩次實驗的輪數與比較說明。

## 3. 助教應該了解的內容

### 3.1 必懂觀念與驗收提問

| 問題 | 答案重點 |
|---|---|
| Task 函式的三條規則？ | `void fn(void *)`、不可 return、迴圈內要讓出 CPU |
| `vTaskDelay` 與忙等的差別？ | 前者進 Blocked 讓出 CPU；後者空轉 |
| ESP32 的 `delay()` 呢？ | 內部呼叫 `vTaskDelay`，行為相同（簡報說的「忙碌等待」是 `while (millis()...)` 那種） |
| 堆疊單位？ | ESP-IDF 是 byte；標準 FreeRTOS 是 word |
| 要呼叫 `vTaskStartScheduler()` 嗎？ | 不用，開機時已啟動 |
| `loop()` 是什麼？ | `loopTask`，優先權 1，Core 1 |
| `vTaskDelay` 與 `vTaskDelayUntil`？ | 前者從呼叫當下起算；後者固定週期喚醒 |

### 3.2 參考程式要知道的事

- `advanced/src/main.cpp` 目前 `TASK_B_CORE = 0`，**是實驗 2 的設定**（檔頭註解卻說預設同在 Core 1）。示範實驗 1 前改成 1。
- `busyWork` 看的是**經過時間**不是 CPU 時間：被搶佔的期間也算在 300 ms 內。所以實驗 1 中 TaskA **不會餓死**，推算（非實測）約為 TaskB : TaskA ≈ 2 : 1，TaskA 的 `elapsed` 約 400 ms；實驗 2 約 1 : 1、`elapsed` 約 300 ms。學生看到「只差兩倍」是正常的。
- 輪數是開機後的累計值，比較時要在相同時間點讀取。
- Core 0 的 IDLE Task 受看門狗監看；放在 Core 0 的 Task 若拿掉每輪的 `vTaskDelay`，會觸發 watchdog。

## 4. Demo 常見問題與解法

| 現象 | 可能原因 | 解法 |
|---|---|---|
| `Stack canary watchpoint triggered` | 堆疊太小 | 有 `Serial` 的 Task 給 4096；訊息裡有 Task 名稱 |
| `Task watchdog got triggered` | Task 沒讓出 CPU | 迴圈加 `vTaskDelay` |
| 開機就一直重開 | Task 函式 return 或沒有無窮迴圈 | 加 `while (1)` |
| 編譯錯誤在 `xTaskCreatePinnedToCore` | Task 簽章不對、參數順序錯 | 七個參數：函式、名稱、堆疊、參數、優先權、handle、核心 |
| 只有一個 Task 在動 | 高優先權 Task 不讓出 | 加 `vTaskDelay` |
| 改優先權沒效果 | 兩個 Task 在不同核心 | 這是實驗重點，看 `xPortGetCoreID()` |
| `busyWork` 改用 `vTaskDelay` 後看不出差異 | 兩邊都在睡覺，沒有競爭 | 用忙碌迴圈 |
| 兩次實驗數據一樣 | `TASK_B_CORE` 沒改或沒重燒 | 檢查開機印出的核心編號 |
| Serial 訊息交錯 | 多 Task 同時印 | 正常，LAB 6 用 Mutex 解決 |
| POT 值不變 | 中間腳沒接 GPIO 34 | 檢查接線 |
| `loop()` 空著後異常 | `loopTask` 全速空轉 | 放 `vTaskDelay` |

---

課程 GitHub：https://github.com/bobble1118/2026-MCULAB
