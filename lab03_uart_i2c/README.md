# LAB 3 — UART & I2C｜設計文檔（助教用）

> 依據：`LAB03-UART-I2C.pptx`、`basic/`、`basic_i2c/`、`advanced/`。
> 本課核心問題：**MCU 如何與其他晶片對話？**

## 1. LAB 設計

### 1.1 教學目標

| 觀念 | 學生要能做到 |
|---|---|
| 序列通訊與通訊協定 | 說明為何一次傳一個 bit、為何要事先約定規則 |
| UART | TX/RX 交叉、非同步、鮑率、單工／半雙工／全雙工、frame 格式 |
| 時序圖 | 看得懂 edge 與取樣點 |
| 指令解析 | 用固定大小 `char` 陣列收一整行，含邊界檢查 |
| I2C | SDA/SCL、Master/Slave、位址、open-drain、START/STOP、ACK/NACK |
| 外部函式庫 | 用 `lib_deps` 安裝並讀取 BME280 |

授課順序（簡報）：通訊介面 → UART → 鮑率 → 傳輸方向 → 時序圖 → frame → 用途與錯誤 → 收指令 → I2C → open-drain → 協定 → 位址 → 一次完整讀取 → Scanner → 函式庫 → 實作。

### 1.2 硬體

```text
GPIO 25 ──[220Ω]── LED ── GND
3V3 → BME280 VIN（不要接 5V）   GND → GND
GPIO 21 → SDA                    GPIO 22 → SCL
GPIO 34 → 可變電阻中間腳（Advanced 的 GET ADC）
```

GPIO 1 / 3 是 UART0（接板載 USB 晶片），不可另接元件。

### 1.3 任務規格

- **Basic A（專案 `LAB03_組別`）**：指令 `LED ON`、`LED OFF`、`HELP`、`STATUS`（LED 狀態 + 開機秒數）；不分大小寫；未知指令回 `ERROR`；緩衝區要有邊界檢查，超長字串不能當機。
- **Basic B（專案 `LAB03_組別_i2c`）**：先跑 I2C Scanner 記錄位址，再初始化 BME280（0x76 / 0x77 都試），找不到要明確報錯；每 2 秒印溫濕壓，數值合理（20–35 °C、30–80 %、950–1030 hPa）。
- **Advanced**：整合 A、B；新增 `LED BLINK`（2 Hz）、`GET ADC`（讀值與電壓）、`GET SENSOR`（立刻讀一次）、`REPORT ON/OFF`（每 2 秒自動回報）；含 Basic 指令；閃爍與回報時打字指令仍要即時回應。

### 1.4 參考程式架構

`Serial.available()` 逐字讀 → 遇 `\r`/`\n` 結束一行 → 轉大寫 → `strcmp` 分派。Advanced 的 `loop()` 做三件事：收指令、BLINK（250 ms 反轉）、週期回報（2000 ms），全部非阻塞。

## 2. 評分標準

| 項目 | 占比 | 說明 |
|---|---:|---|
| Basic（A + B） | 50% | 現場 demo |
| Advanced | 25% | 現場 demo |
| 實驗報告 | 25% | Ecourse2，**11/22 23:59** 截止，遲交 0 分 |

當天 demo 未通過：可在指定時間補測一次，該部分分數 8 折。

> 簡報只定大項占比，下面的細項配分是建議值。

### 2.1 Basic 評判標準（50 分）

**A. UART（25 分）**

| 檢查項目 | 輸入 | 預期 | 配分 |
|---|---|---|---:|
| LED 控制 | `LED ON`、`LED OFF` | LED 亮／滅並回覆 | 8 |
| STATUS、HELP | 兩個指令 | STATUS 有狀態與秒數；HELP 列指令 | 7 |
| 不分大小寫 | `led on` | 正常執行 | 4 |
| 未知指令 | `abc` | 回 `ERROR` | 3 |
| 邊界檢查 | 連打 60 個字元 | 不當機，之後指令仍可用 | 3 |

**B. I2C（25 分）**

| 檢查項目 | 怎麼測 | 配分 |
|---|---|---:|
| Scanner 與位址 | 開機輸出看到 0x76 或 0x77 | 7 |
| 三個物理量每 2 秒輸出且合理 | 看 Serial | 13 |
| 找不到感測器時明確報錯 | 拔掉 SDA 後按 EN | 5 |

濕度超出 30–80 %（雨天常見）或溫度偏高 2–5 °C **不扣分**。

### 2.2 Advanced 評判標準（25 分）

| 檢查項目 | 怎麼測 | 配分 |
|---|---|---:|
| Basic 指令仍可用 | `LED ON`、`STATUS`、`HELP`（內容含新指令） | 4 |
| `LED BLINK` 2 Hz | 目視約每秒閃兩次 | 5 |
| `GET ADC` | 轉旋鈕後再下指令，讀值與電壓跟著變 | 4 |
| `GET SENSOR` | 立刻印一次 | 2 |
| `REPORT ON/OFF` | 每 2 秒回報；OFF 後停止 | 5 |
| 即時回應 | BLINK + REPORT ON 時下指令，立刻有反應 | 5 |

`GET SENSOR` 寫在簡報備忘稿與參考程式，投影片本文未列；不確定學生是否聽到時，這 2 分從寬。

### 2.3 實驗報告（25%）

先打 0–100 分再乘 25%。必備〈實驗過程與討論〉、〈實驗方法與紀錄〉、〈心得〉三段，**缺一段扣 10 分，最低 75**；區間 75–95，一般約 80，寫得認真可到 95。需含 Scanner 掃到的位址、指令測試畫面、感測器輸出。

## 3. 助教應該了解的內容

### 3.1 必懂觀念與驗收提問

| 問題 | 答案重點 |
|---|---|
| 鮑率不一致會怎樣？ | 取樣點對不上，出現亂碼／framing error |
| UART 與 I2C 最大差別？ | UART 非同步、一對一、LSB 先送；I2C 有 SCL、多裝置靠位址、MSB 先送 |
| I2C 為何要上拉？ | open-drain 只能拉低；放開時靠電阻回高電位 |
| 為什麼用 `char[]` 不用 `String`？ | 避免反覆配置造成記憶體碎片 |
| `bme.readTemperature()` 背後做了什麼？ | START + 位址寫 → ACK → 暫存器 0xFA → repeated START + 位址讀 → 回傳原始值 → 套校正公式 |
| 0x76 送出的位元組？ | 寫 0xEC、讀 0xED |

### 3.2 參考程式要知道的事

- 超過 31 個字元時印 `ERROR: command too long` 後清空，**同一行剩下的字仍會被收成下一個指令**，所以可能再多一行 `unknown command`。不算學生錯誤。
- 投影片寫「實作三個指令」但列了四個，以四個（含 HELP、STATUS）為準。
- 只寫 `Adafruit BME280 Library` 不寫 `Adafruit Unified Sensor` 會找不到 `Adafruit_Sensor.h`。
- BME280 位址由 SDO 決定：GND → 0x76，VDD → 0x77。
- **BMP280 冒充**：沒有濕度，chip ID 0x58（BME280 是 0x60），`bme.begin()` 會失敗。這是料件問題，換件且不扣分。
- `basic_i2c` 與 `advanced` 第一次編譯要網路下載函式庫。

## 4. Demo 常見問題與解法

| 現象 | 可能原因 | 解法 |
|---|---|---|
| 打字看不到自己輸入的內容 | PlatformIO Monitor 預設不回顯 | `platformio.ini` 加 `monitor_echo = yes` 與 `monitor_filters = send_on_enter` |
| 打錯按 Backspace 後指令變未知 | Monitor 逐字送出，Backspace 也進了緩衝區 | 同上，用 `send_on_enter` |
| 按 Enter 沒反應 | 只判斷 `\n` 或只判斷 `\r` | 兩個都判斷 |
| 指令永遠不匹配 | 用 `==` 比字串、忘了補 `'\0'` | 用 `strcmp`，結尾補 `'\0'` |
| Scanner 找不到裝置 | SDA/SCL 接反、VIN/GND 沒接、模組排針沒焊牢 | 先查線，不要先改程式 |
| 掃得到但 `bme.begin` 失敗 | 位址寫錯，或是 BMP280 | 兩個位址都試；讀 chip ID |
| `Adafruit_Sensor.h: No such file` | 少一個 `lib_deps` | 兩個函式庫都寫 |
| 函式庫下載失敗 | 教室網路 | 先用熱點或事先編譯一次 |
| BLINK／REPORT 時指令很鈍 | 用了 `delay()` | 改 `millis()` |
| 回報訊息插進正在打的字 | 週期輸出與輸入共用同一畫面 | 正常現象，指令仍會執行 |
| 溫度明顯偏高 | 模組自體發熱 | 正常 |
| 亂碼 | 鮑率不一致 | `Serial.begin`、`monitor_speed` 都 115200 |

---

課程 GitHub：https://github.com/bobble1118/2026-MCULAB
