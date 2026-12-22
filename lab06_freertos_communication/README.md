# LAB 6 — FreeRTOS 通訊｜設計文檔（助教用）

> 依據：`LAB06-FreeRTOS-Communication.pptx`、`basic/`、`advanced/`。
> 本課核心問題：**這些 Task 之間如何協調？**

## 1. LAB 設計

### 1.1 教學目標

| 觀念 | 學生要能做到 |
|---|---|
| 全域變數的三個問題 | 說明資料撕裂、資料遺失、輸出交錯 |
| Queue | Producer/Consumer、複製語意、等待時間 |
| Binary / Counting Semaphore | ISR 通知 Task、事件計數 |
| Mutex | 保護 Serial；與 Semaphore 的差別 |
| 優先權反轉與繼承 | 能畫出 L / M / H 的情境 |

授課順序（簡報）：回顧 → 三個問題 → 資料撕裂 → 三種工具 → Queue → 等待時間 → Semaphore → ISR 喚醒 → Counting → Mutex → 比較 → 優先權反轉 → 常見錯誤 → RTOS 與六個 LAB 總結 → 實作。

### 1.2 硬體

```text
GPIO 25 ──[220Ω]── LED1        GPIO 27 ──[220Ω]── LED3 (PWM)
GPIO  4 ── 按鈕 ── GND         GPIO 34 ── 可變電阻中間腳
GPIO 21 / 22 ── BME280 SDA / SCL（VIN 接 3V3）
```

### 1.3 任務規格

- **Basic**：`lib_deps` 加 BME280（同 LAB 3）；定義 `struct SensorData`（時間戳 + ADC + 溫度…）；`xQueueCreate(5, sizeof(SensorData))` 並檢查 NULL；`SensorTask` 每 500 ms 送一筆；`UARTTask` 用 `portMAX_DELAY` 接收並印出；Queue 滿要警告；印 `uxQueueMessagesWaiting()`。
- **Advanced**：按鈕 ISR 以 `xSemaphoreGiveFromISR()` 喚醒 `ButtonTask`，每按一次切換 `FOLLOW_POT → FIXED_50% → OFF`；`ControlTask` 依模式驅動 LED3 PWM；所有 Task 的輸出都經 `safePrintln()`；三個物件都檢查是否建立成功；ISR 做 250 ms 去彈跳。

### 1.4 參考程式架構

```text
SensorTask(1) ──sensorQueue──► ControlTask(2) ──► LED3 PWM
按鈕 ISR ──buttonSemaphore──► ButtonTask(3) ──► 切換模式
三個 Task 的輸出 ──serialMutex──► Serial           （括號內為優先權）
```

Basic 中 Consumer 優先權 2、Producer 1。所有 Task 釘 Core 1。順序：**先建 RTOS 物件，再建 Task、掛中斷**。

## 2. 評分標準

| 項目 | 占比 | 說明 |
|---|---:|---|
| Basic | 50% | 現場 demo；做出來即滿分 50 |
| Advanced | 25% | 依實驗結果按 2.2 給分 |
| 實驗報告 | 25% | Ecourse2，**12/20 23:59** 截止，遲交 0 分 |

當天 demo 未通過：可在指定時間補測一次，該部分分數 8 折。

> Advanced 細項配分是建議值（簡報只列要求與總占比）。

### 2.1 Basic 評判標準（50 分）

下列全部符合即給 50；有缺就請學生現場修正。

- [ ] `struct` 至少含時間戳、ADC、溫度
- [ ] Queue 長度 5，有檢查 NULL，先建 Queue 再建 Task
- [ ] 約每 500 ms 印一筆，數值會隨旋鈕改變
- [ ] Consumer 用 `portMAX_DELAY`，沒有輪詢全域變數
- [ ] 有印 queue depth
- [ ] Queue 滿會印警告（在 Consumer 加 `vTaskDelay(pdMS_TO_TICKS(2000))`，數秒後應出現）

### 2.2 Advanced 評判標準（25 分）

| 檢查項目 | 通過條件 | 配分 |
|---|---|---:|
| Semaphore 喚醒 ButtonTask | ISR 用 `FromISR` 版本，Task 用 `portMAX_DELAY` 等待，沒有旗標輪詢 | 7 |
| 三模式切換 | 旋鈕控制亮度 → 固定半亮 → 全暗 → 循環 | 7 |
| 去彈跳 | 按一下只切一次 | 3 |
| Mutex 保護輸出 | 所有 Task 走 `safePrintln`，整行不交錯 | 5 |
| 三物件檢查 | Queue、Semaphore、Mutex 都判斷 NULL | 3 |

### 2.3 實驗報告（25%）

先打 0–100 分再乘 25%。

- 必備：〈實驗過程與討論〉（過程、問題與解法）、〈實驗方法與紀錄〉（Basic 與 Advanced 程式碼、邏輯與原因、Serial／照片／量測結果）、〈心得〉。
- **缺一段扣 10 分，最低 75**。
- 分數落在 **75–95**：著重實驗方法敘述是否完整；一般約 80，很認真者可直接給 95。

## 3. 助教應該了解的內容

### 3.1 必懂觀念與驗收提問

| 問題 | 答案重點 |
|---|---|
| Queue 為何能避免撕裂？ | 整筆**複製**進出，過程不被打斷 |
| 為什麼用區域變數 `data` 送也安全？ | 送的是複本，不是指標 |
| Binary 與 Counting 的差別？ | Binary 上限 1，多次 Give 會合併；Counting 會累計 |
| Mutex 與 Binary Semaphore？ | Mutex 有擁有者、有優先權繼承；Semaphore 任何人（含 ISR）可 Give |
| 什麼是優先權反轉？ | H 等 L 的鎖，L 被 M 搶走 CPU；繼承讓 L 暫升到 H |
| ISR 能用 Mutex 嗎？ | 不能 |
| `portYIELD_FROM_ISR` 的作用？ | 被喚醒的 Task 優先權較高時，ISR 結束立刻切換 |

### 3.2 注意事項

- 簡報備忘稿說 Counting Semaphore 的值可為「正負整數」，**不正確**：FreeRTOS 的計數值範圍是 0 到上限。學生問起請更正。
- `xSemaphoreCreateBinary()` 建立後是空的，這是想要的行為。
- `safePrintln` 拿不到鎖（100 ms）會丟掉該行，屬設計取捨。
- 先用 `snprintf` 組整行再印；分多次 `print` 仍可能被插隊。
- 沒有 BME280 時參考程式仍可跑（只印 ADC），可用來分辨是感測器還是 RTOS 的問題。

## 4. Demo 常見問題與解法

| 現象 | 可能原因 | 解法 |
|---|---|---|
| `Guru Meditation (LoadProhibited)` | 用到 NULL 的 Queue/Semaphore，或 Task 比物件先建 | 先建物件並檢查 NULL |
| 一按按鈕就當機 | ISR 用了 `xSemaphoreGive()` | 改 `xSemaphoreGiveFromISR()` |
| 按鈕沒反應 | 沒 `attachInterrupt`、沒 `INPUT_PULLUP`、接錯腳 | 檢查 GPIO 4 |
| 按一下跳兩個模式 | 沒去彈跳，或長按後放開的彈跳（參考解答也可能） | ISR 250 ms 過濾；Task 醒來後延遲 20 ms 確認仍為 LOW |
| 跑一下就沒有任何輸出 | `Take` Mutex 後沒 `Give`（含提早 return） | 每個 Take 對應一個 Give |
| 一直 `Queue FULL` | Consumer 太慢、優先權低，或留著測試用 delay | 提高 Consumer 優先權、移除 delay |
| 輸出仍交錯 | 有地方直接 `Serial.print` | 全部改走 `safePrintln` |
| 資料欄位錯亂 | 建 Queue 的大小與型別不符 | 用 `sizeof(SensorData)` |
| `Stack canary` | 堆疊太小（`snprintf` 很吃堆疊） | 4096 |
| LED3 不亮 | `ledcWrite` 傳腳位、用了 3.x API | 2.0.17 用通道號 |
| 模式 OFF 後以為當機 | duty 不變就不印 | 按按鈕看模式訊息 |
| BME280 not available | 接線或位址；BMP280 | 先跑 LAB 3 的 Scanner |

---

課程 GitHub：https://github.com/bobble1118/2026-MCULAB
