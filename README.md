# RP2040 Host Monitor

使用 Raspberry Pi Pico W（RP2040）+ Wi-Fi TCP 即時監控樹莓派主機系統狀態。

## 系統架構

```
┌──────────────────┐         Wi-Fi TCP          ┌──────────────────┐
│   Raspberry Pi   │  ──────────────────────►   │   RP2040 Pico W   │
│  (Host Monitor)  │    192.168.0.101:8080     │  (Wi-Fi Client)  │
│                  │   CPU / RAM / DISK / TEMP  │                  │
│ sender-tcp-server│                            │  ST7789 LCD      │
│   (Python)       │                            │  240x240 SPI1    │
└──────────────────┘                            └──────────────────┘
```

## 硬體

- **MCU：** Raspberry Pi Pico W（RP2040 + CYW43439 Wi-Fi）
- **LCD：** 1.3" ST7789 240x240 SPI（SPI1）
- **接線：** CS=9, DC=8, RST=12, BL=13, MOSI=11, SCLK=10

## 目錄結構

```
device/             # RP2040 韌體（Arduino）
  └── rp2040_device.ino

host/               # 主機端 Python Server
  └── sender-tcp-server.py
```

## 安裝

### RP2040 韌體燒錄

```bash
arduino-cli compile -b rp2040:rp2040:rpipicow ~/rp2040-host-monitor/device/rp2040_device.ino
arduino-cli upload -b rp2040:rp2040:rpipicow -p /dev/ttyACM0 ~/rp2040-host-monitor/device/rp2040_device.ino
```

燒錄前確認 `rp2040_device.ino` 中的 Wi-Fi 帳密與主機 IP 正確。

### 主機端 Server

```bash
pip install psutil
python3 host/sender-tcp-server.py
```

## 資料格式

每 2 秒推送一次：
```
CPU:{value}|RAM:{value}|DISK:{value}|TEMP:{value}
```

## LCD 顯示

2x2 方格佈局（240x240）：

| CPU（淺藍） | RAM（深藍） |
|------------|------------|
| DISK（深藍） | TEMP（橙） |

無閃爍更新：僅重繪數值區域，標籤與方框不更動。

## Wi-Fi / 網路設定

| 參數 | 預設值 |
|------|--------|
| Wi-Fi SSID | homewifi |
| Wi-Fi 密碼 | （自行修改） |
| 主機 IP | 192.168.0.101 |
| TCP Port | 8080 |
| RP2040 IP | 192.168.0.145（自動取得） |

## 技術細節

- **RP2040：** Wi-Fi TCP Client + SPI1 LCD（ST7789）+ 字型 `FreeSans9pt7b`
- **主機：** Python TCP Server，使用 `psutil` 讀取真實系統數據
- **LCD 更新：** `updateMetricValue()` 只清除數值區（y+18），不重繪方框杜絕閃爍
- **連線恢復：** TCP 連線成功後呼叫 `initDisplay()` 重繪完整畫面

## 文件

完整說明：[RP2040-樹莓派系統監控.md](https://github.com/tearice3973tw/rp2040-host-monitor/blob/main/device/../../../mnt/nas/Notes/%F0%9F%94%A7/RP2040-%E6%A0%91%E8%8E%93%E6%B4%BE%E7%B3%BB%E7%B5%B1%E7%9B%A3%E6%8E%A7.md)（本地路徑）

---

**⚠️ 僅供個人研究與學習使用。**