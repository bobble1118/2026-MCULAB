# 2026 微處理機實驗（MCU LAB）

中正大學微處理機實驗課程教材。使用 ESP32-DevKit (WROOM-32)、PlatformIO、Arduino core 2.0.17。

## 課程內容

| LAB | 主題 | 核心問題 |
|---|---|---|
| [LAB 1](lab01_gpio/) | GPIO | MCU 如何與外部硬體互動？ |
| [LAB 2](lab02_adc_pwm/) | ADC / PWM | 現實世界類比訊號如何進出 MCU？ |
| [LAB 3](lab03_uart_i2c/) | UART / I2C | MCU 如何與其他晶片對話？ |
| [LAB 4](lab04_timer_interrupt/) | Timer / Interrupt | 時間從哪裡來？事件如何打斷主流程？ |
| [LAB 5](lab05_freertos/) | FreeRTOS 基礎 | 一顆 MCU 如何同時做很多事？ |
| [LAB 6](lab06_freertos_communication/) | FreeRTOS 通訊 | 這些 Task 之間如何協調？ |

## 專案結構

```text
.
├── lab0X_主題/
│   ├── README.md        設計文檔：LAB 設計、評分標準、助教須知、demo 問題排除
│   ├── LAB0X-*.pptx/pdf 上課簡報
│   ├── basic/           Basic 參考程式（PlatformIO 專案）
│   ├── basic_i2c/       僅 LAB 3：Basic B 參考程式
│   └── advanced/        Advanced 參考程式
├── 環境設置.pptx/pdf     VS Code + PlatformIO 安裝與第一支程式
├── 微處理機 LABx.docx    實驗報告模板
├── 微處理機實驗_極簡教學模板.pptx   簡報模板
└── 耗材.xlsx             元件清單
```

## 開始使用

1. 依 `環境設置.pdf` 安裝 VS Code 與 PlatformIO。
2. VS Code → `File → Open Folder` → 選任一 `basic/` 或 `advanced/` 資料夾。
3. Build → Upload → Serial Monitor（115200）。
