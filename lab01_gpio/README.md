# LAB 1 — GPIO & MCU Fundamentals｜設計文檔（助教用）

> 依據：`LAB01-GPIO.pptx`、`basic/`、`advanced/`。
> 本課核心問題：**MCU 如何與外部硬體互動？**

## 1. LAB 設計

### 1.1 教學目標

| 觀念 | 學生要能做到 |
|---|---|
| MCU 的程式永遠不結束 | 理解 `loop()` 是無窮迴圈 |
| GPIO 輸入／輸出、HIGH (3.3V)／LOW (0V) | 正確使用 `pinMode`、`digitalRead`、`digitalWrite` |
| Floating 與上下拉電阻 | 解釋 `INPUT_PULLUP` 之下「按下 = LOW」 |
| Polling | 自己寫出按鈕輪詢 |
| 有限狀態機 (FSM) | 用 `enum` + `switch` 管理狀態 |
| Blocking vs Non-blocking | 用 `millis()` 取代 `delay()` |

授課順序（簡報）：MCU → FSM → GPIO → Floating → 上下拉 → Polling → 阻塞／非阻塞 → 實作。

### 1.2 硬體

```text
GPIO 25 ──[220Ω]── LED(長腳朝 GPIO) ── GND
GPIO  4 ── 按鈕 ── GND        （INPUT_PULLUP，免外接電阻）
```

材料：ESP32-DevKit、LED ×1、220Ω ×1、按鈕 ×1、麵包板、杜邦線、USB 資料線。

### 1.3 任務規格

- **Basic**：Polling 讀按鈕，用 FSM 切換 `OFF → ON → BLINK（每 300 ms 反轉）→ OFF`。
- **Advanced**：同一個 `loop()` 再維護 Heartbeat，任何狀態下每 500 ms 印一行遞增訊息（誤差 ±50 ms，含 BLINK）；按鈕在任何狀態都要即時反應（快速點按兩下，兩次都要偵測到並印出）。

### 1.4 參考程式架構

`loop()` 分三段，全程沒有 `delay()`：

1. 按鈕：50 ms 去彈跳 + falling edge 偵測 → `currentState = (currentState + 1) % STATE_COUNT`
2. 依 `currentState` 控制 LED（BLINK 用 `millis()` 計時）
3. （Advanced）Heartbeat：`millis() - lastHeartbeat >= 500`

## 2. 評分標準

| 項目 | 占比 | 驗收方式 |
|---|---:|---|
| Basic | 50% | **當天現場 demo** |
| Advanced | 25% | **本 LAB 不需現場 demo**，結果寫進實驗報告 |
| 實驗報告 | 25% | Ecourse2，**10/11 23:59** 截止，遲交 0 分 |

當天 demo 未通過：可在指定時間補測一次，該部分分數 8 折。

> 簡報只定大項占比，下面的細項配分是建議值，用來讓不同助教給分一致。

### 2.1 Basic 評判標準（50 分）

| 檢查項目 | 怎麼測 | 配分 |
|---|---|---:|
| 接線正確 | GPIO 25 輸出且 LED 有串電阻、GPIO 4 輸入 | 10 |
| 三狀態正確且會繞回 | 連按 4 次：OFF→ON→BLINK→OFF→ON | 20 |
| BLINK 週期 | 約 300 ms 反轉（目視約每秒 1.7 次亮滅） | 10 |
| 按一下只跳一次 | 按住 2 秒不放，狀態不可連跳 | 10 |

- **通過**：四項都過。
- BLINK 用 `delay()` 寫、按久一點才切得過去：Basic 仍給分（非阻塞是 Advanced 的考點）。
- 看不到 Serial 輸出不扣分（規格未要求），但建議印狀態方便除錯。

### 2.2 Advanced 評判標準（25 分，看報告）

| 檢查項目 | 報告中需要看到 | 配分 |
|---|---|---:|
| Heartbeat 每 500 ms 遞增 | Serial 截圖，**最好帶時間戳**，相鄰兩行 450–550 ms | 10 |
| BLINK 狀態下心跳不受影響 | 截圖包含 `State 2 -> LED BLINK` 之後的心跳 | 5 |
| 按鈕即時、快速兩下不漏 | 截圖有連續兩次狀態改變 | 5 |
| 非阻塞寫法與說明 | 程式沒有用 `delay()` 控制閃爍／心跳，並能解釋為什麼 | 5 |

### 2.3 實驗報告（25%）

先打 0–100 分再乘 25%。

- 必備三段：〈實驗過程與討論〉、〈實驗方法與紀錄〉、〈心得〉。**缺一段扣 10 分，最低 75**。
- 分數區間 75–95，一般約 80，寫得認真（尤其實驗方法完整）可到 95。（依 LAB 6 評分標準，全學期比照）
- 實驗方法需含：Basic 與 Advanced 程式碼、程式邏輯（含為什麼）、實驗結果。
- 命名：`LAB01_學號_姓名`。

## 3. 助教應該了解的內容

### 3.1 必懂觀念與驗收提問

| 問題 | 答案重點 |
|---|---|
| `INPUT_PULLUP` 為何按下讀到 LOW？ | 內部約 45 kΩ 把腳位拉到 3.3V；按下時直接接 GND，電位被拉到約 0V |
| 改成 `INPUT` 且不接東西會讀到什麼？ | 不確定（floating），受雜訊影響亂跳 |
| 為什麼 LED 要串電阻？ | 限流。I ≈ (3.3 − 2.0) / 220 ≈ 6 mA；不串可能燒 LED 或 GPIO |
| 為什麼要邊緣偵測？ | `loop()` 每秒跑數十萬次，只看電位的話按一下會跳很多次 |
| 為什麼要去彈跳？ | 機械接點接觸瞬間會抖動數 ms |
| `delay(300)` 期間 MCU 在做什麼？ | 空等，不會執行 `digitalRead`，按鈕事件會漏掉 |

**確認是自己做的**：請學生 30 秒內把 LED 改接 GPIO 26。改一行常數就完成代表看得懂程式。

### 3.2 注意事項

- 學生用 **PlatformIO New Project** 建立 `LAB01_組別`；`platformio.ini` 要有 `platform = espressif32 @ 6.10.0` 與 `monitor_speed = 115200`（精靈預設沒有後者）。
- `.cpp` 第一行要 `#include <Arduino.h>`。
- ESP32 是 3.3V 系統，不可把 5V 灌進 GPIO。
- 課堂前：備一組接好的示範板、電阻分袋貼標籤、確認 USB 線是資料線。
- 建議示範：改成 `INPUT`、拔掉按鈕線，持續印 `digitalRead()`，讓學生看到亂跳。
- 驗收心跳最快的方法：拿碼表看 5 秒約跳 10 次（9–11）；要精準就在 `platformio.ini` 加 `monitor_filters = time`。**一定要在 BLINK 狀態測。**

## 4. Demo 常見問題與解法

| 現象 | 可能原因 | 解法 |
|---|---|---|
| LED 完全不亮 | LED 接反、沒接 GND、麵包板同排認知錯誤 | LED 轉 180°；確認回路到 GND |
| LED 恆亮或按鈕沒作用 | 按鈕接到內部本來就相通的兩腳 | 按鈕跨中間溝槽，取對角兩腳 |
| 行為相反（放開才亮） | 寫成 `== HIGH` | PULLUP 下按下是 LOW |
| 按一下跳 2–3 個狀態 | 沒去彈跳 | 加 50 ms 去彈跳 |
| 按住時狀態狂跳 | 沒做邊緣偵測 | 比較前後兩次讀值，只在 HIGH→LOW 轉換 |
| BLINK 時按鈕遲鈍、心跳卡頓 | 用了 `delay()` | 改 `millis()` 非阻塞計時 |
| 心跳數字跳太快 | 每圈都印，或忘了更新 `lastHeartbeat` | 在 `if` 裡更新時間 |
| Serial 亂碼 | 鮑率不一致 | `Serial.begin` 與 `monitor_speed` 都設 115200 |
| 燒錄出現 `could not open port` | Serial Monitor 或其他程式佔用 COM port | 關掉 Monitor（`Ctrl+C`）再燒 |
| 燒錄出現 `Timed out waiting for packet header` | 板子沒進下載模式 | 燒錄開始時按住 BOOT 鍵 |
| 找不到 COM port | USB 線只能充電、缺驅動 | 換資料線；裝 CP210x / CH340 驅動 |
| 一堆 `not declared` | 少了 `#include <Arduino.h>` | 補上 |

---

課程 GitHub：https://github.com/bobble1118/2026-MCULAB
