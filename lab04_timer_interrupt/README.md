# LAB 4 — Timer & Interrupt｜設計文檔（助教用）

> 依據：`LAB04-Timer-Interrupt.pptx`、`basic/`、`advanced/`。
> 本課核心問題：**時間從哪裡來？事件如何打斷主流程？**（課程中最重要的一堂）

## 1. LAB 設計

### 1.1 教學目標

| 觀念 | 學生要能做到 |
|---|---|
| Blocking 的代價與 `millis()` | 寫出 `now - prev >= INTERVAL`，型別用 `unsigned long` |
| Timer、Prescaler、Alarm | 80 MHz ÷ 80 = 1 MHz，1 tick = 1 µs |
| 頻率／週期／反轉間隔 | 反轉間隔 = 週期的一半 |
| Polling vs Interrupt、ISR | 說明中斷流程、延遲與「合併」 |
| ISR 三準則 | 短、`volatile`、`IRAM_ATTR` |
| ISR 效能 | CPU 負載 = ISR 耗時 × 中斷頻率 |

授課順序（簡報）：delay 問題 → millis → 時間來源 → 頻率換算 → Polling vs Interrupt → ISR → 中斷流程 → 延遲與合併 → 三準則 → 負載 → 可做／不可做 → 按鈕中斷 → volatile → ISR 與 loop 互動 → Timer → 實作。

### 1.2 硬體

```text
GPIO 25 ──[220Ω]── LED1 ── GND
GPIO  4 ── 按鈕 ── GND   （INPUT_PULLUP，FALLING 觸發）
```

Advanced 的感測器是軟體 LFSR，不需外接硬體。

### 1.3 任務規格

- **Basic**：硬體 Timer 中斷驅動 LED1 閃爍（不用 `millis()`）；按鈕外部中斷切換 1 → 2 → 4 → 1 Hz，Serial 印目前頻率；ISR 遵守三準則並做 200 ms 去彈跳；在 `loop()` 加 `delay(3000)` 後 LED 仍準時。
- **Advanced**：Timer 1 每 50 µs（20 kHz）呼叫 `nextSample()`（0–1023）；每秒印 `mean`（最近 1024 筆平均）、`isr_avg`、`loop/s`。
  - Step 1 直覺版：每筆樣本在 ISR 裡重算整個視窗。
  - Step 2 重構版：ISR 平均 < 5 µs；LED1 全程由 Timer 0 以 1 Hz 閃爍。

| 頻率 | 反轉間隔 | Alarm（µs） |
|---|---|---|
| 1 Hz | 500 ms | 500000 |
| 2 Hz | 250 ms | 250000 |
| 4 Hz | 125 ms | 125000 |

### 1.4 參考程式架構

- Basic：Timer ISR 只反轉 LED；按鈕 ISR 只設旗標；`loop()` 看到旗標後改 alarm 值並 `timerWrite(t, 0)`。Timer 只 `timerBegin` 一次。
- Advanced：`#define ISR_DOES_ALL` 切換兩版（`1` = 直覺版、`0` = 重構版）。重構版 ISR 只存一筆，`loop()` 每秒算一次平均。

## 2. 評分標準

| 項目 | 占比 | 說明 |
|---|---:|---|
| Basic | 50% | 現場 demo |
| Advanced | 25% | 現場 demo + 報告量測表 |
| 實驗報告 | 25% | Ecourse2，**11/30 23:59** 截止，遲交 0 分 |

當天 demo 未通過：可在指定時間補測一次，該部分分數 8 折。

> 簡報只定大項占比，下面的細項配分是建議值。

### 2.1 Basic 評判標準（50 分）

| 檢查項目 | 怎麼測 | 配分 |
|---|---|---:|
| LED 由硬體 Timer 驅動 | 看程式有 `timerBegin` / `timerAlarmWrite`，閃爍不靠 `millis()` | 10 |
| 按鈕中斷切換三頻率並印出 | 連按 3 次回到 1 Hz | 15 |
| 按一下只跳一個模式 | 短按、長按各試幾次 | 10 |
| ISR 三準則 | ISR 內無 `Serial`／`delay`；共享變數 `volatile`；有 `IRAM_ATTR` | 10 |
| `delay(3000)` 測試 | `loop()` 加入後 LED 仍準時閃 | 5 |

`delay(3000)` 期間**頻率切換最多晚 3 秒是正常的**（旗標要等 `loop()` 處理），不扣分；重點是 LED 閃爍不受影響。

### 2.2 Advanced 評判標準（25 分）

| 檢查項目 | 通過條件 | 配分 |
|---|---|---:|
| Step 1 有數據 | 量測表記錄 `isr_avg`、`loop/s` | 5 |
| 重構版 ISR 耗時 | 平均 < 5 µs | 8 |
| `loop/s` 明顯高於直覺版 | 兩版數據對照 | 4 |
| `mean` 正確 | 兩版都約 512（490–530）且彼此接近 | 4 |
| LED1 全程 1 Hz | 目視 | 2 |
| 負載預測與實測比對 | 能用 `isr_avg × 20 kHz` 算出負載 | 2 |

### 2.3 實驗報告（25%）

先打 0–100 分再乘 25%。必備〈實驗過程與討論〉、〈實驗方法與紀錄〉、〈心得〉三段，**缺一段扣 10 分，最低 75**；區間 75–95，一般約 80，寫得認真可到 95。需含量測表（版本／ISR 平均／loop/s／LED1 是否準時）與兩題思考題：
1. 為什麼直覺版的 `loop/s` 掉那麼多？
2. 平均值最多晚 1 秒更新可以接受嗎？什麼情況不行？

## 3. 助教應該了解的內容

### 3.1 必懂觀念與驗收提問

| 問題 | 答案重點 |
|---|---|
| 不加 `volatile` 會怎樣？ | 編譯器可能快取變數，`loop()` 永遠看不到 ISR 的修改 |
| `volatile` 等於安全嗎？ | 否，`n++` 是讀-加-寫三步；讓每個變數只有一方寫入，或短暫 `noInterrupts()` |
| 為什麼要 `IRAM_ATTR`？ | 程式平常在外部 Flash，Flash 忙碌時發生中斷會出錯 |
| ISR 太長有什麼後果？ | 主程式停擺、延遲變長、同一中斷合併而漏事件 |
| 20 kHz、ISR 20 µs，負載？ | 40%（週期只有 50 µs） |
| 為什麼 `now - prev` 不寫 `now >= prev + T`？ | `millis()` 約 49.7 天溢位，相減寫法仍正確 |

直覺版慢的原因：ISR 每次做 1024 次加法（O(N)），每秒 20,000 次。重構後 ISR 是 O(1)。其他可接受解法：ISR 內維護 running sum（加新值、減舊值）。

### 3.2 參考程式要知道的事

- `advanced/src/main.cpp` 預設 `ISR_DOES_ALL 1`（直覺版），**示範重構版前要改成 0**。
- Advanced 參考程式**尚未在實機量測**（檔頭有註明）。第一次開課前請先實測，把兩版的 `isr_avg`、`loop/s` 記下來當對照基準。
- 若直覺版 ISR 耗時接近或超過 50 µs，`loop()` 幾乎分不到 CPU，Serial 可能很久才印甚至不印。
- core 2.0.17 要用 `timerBegin(0, 80, true)`、`timerAlarmWrite`、`timerAlarmEnable`；`timerAlarm()` 是 3.x。

## 4. Demo 常見問題與解法

| 現象 | 可能原因 | 解法 |
|---|---|---|
| 1 Hz 看起來是 0.5 Hz | 把週期當反轉間隔 | Alarm = 500000，不是 1000000 |
| 按按鈕完全沒反應 | 共享變數沒 `volatile`、沒 `attachInterrupt` | 補上 |
| 按一下跳 2–3 個模式 | 沒去彈跳 | ISR 內用 `millis()` 過濾 200 ms |
| **長按後放開又跳一次** | 放開時的彈跳也會產生下降緣，且已超過 200 ms（參考解答也可能發生） | 在 `loop()` 延遲約 20 ms 後確認腳位仍為 LOW 才切換 |
| 切換頻率後 LED 停很久 | 目前計數已超過新 alarm | 改 alarm 後 `timerWrite(t, 0)` |
| `timer_isr_callback_add: register interrupt service failed` | 每次切換都重新 `timerBegin` / attach | Timer 只建立一次 |
| 不斷重開、`Guru Meditation` | ISR 裡有 `Serial`、缺 `IRAM_ATTR` | ISR 只設旗標 |
| `'timerAlarm' was not declared` | 用了 3.x API | 改 2.x 寫法 |
| `mean` 一直是 0 或很怪 | LFSR 種子為 0、索引沒繞回 | 種子 0xACE1；`idx & (WINDOW - 1)` |
| `isr_avg` 數值離譜 | cycle 數沒除以 CPU MHz | `cyc / getCpuFrequencyMhz()` |
| 重構後仍 > 5 µs | ISR 內還有迴圈、除法或浮點 | ISR 只存樣本 |
| 兩版 `loop/s` 差不多 | 忘了切換版本，或 `loop()` 內有 `delay()` | 確認 `ISR_DOES_ALL`；拿掉 delay |

---

課程 GitHub：https://github.com/bobble1118/2026-MCULAB
