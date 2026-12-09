# ESP32 RFID 智慧物品借還整理箱（手機螢幕版）

以 **NodeMCU-32S / ESP32-WROOM-32 + RC522** 製作的專題原型。操作：選借出／歸還模式 → 刷已登錄使用者卡 → 開門取放物品並刷物品卡 → 儲存紀錄。刷使用者卡後可持續等待物品卡。借還成功、切換模式或按「結束操作」會清除身分；重啟後也需要重新刷使用者卡。門鎖輸出預設停用，啟用後由 `RELAY_MS` 獨立控制通電時間（預設 2.5 秒）。

## 刷卡蜂鳴器

GPIO25 蜂鳴器在讀到卡片後短叫 100ms（含未登錄卡，並非借還成功音）。兩腳 5V TMBI2A05 需使用 NPN 驅動，設定為主動式、高電位觸發。S9012 是 PNP，不能直接接 GPIO25。完整接線與設定請看 [蜂鳴器說明](docs/buzzer.md)。

## 已實作

- USB 序列埠登錄使用者與物品；UID 不可重複，也不可同時作為使用者與物品。
- 最多 20 位使用者、50 件物品；每人可設定 1～20 件借用上限。
- 每件物品一個標籤；分類統計剩餘量／總量，例如耳機 7/10 需登錄 10 個獨立耳機標籤。
- 明確選擇借出或歸還，避免重複刷卡變成誤歸還。歸還需原借用人刷卡。
- 中文離線網頁：狀態、最後 UID、庫存、借用人、應還時間、額度、最近 20 筆成功紀錄。
- NVS 以單一 JSON key 保存使用者、物品借用狀態與最近紀錄；借還儲存失敗時 RAM 狀態還原，不額外解鎖或延長原解鎖窗口。載入資料異常時停止借還。
- 預設借期 7 天；透過網頁同步瀏覽裝置的時間。斷電後需重新同步，既有應還日期仍保留；未同步的新借用日期顯示「—」，之後同步不會補填。
- 預設用手機螢幕：手機連上 ESP32 自建 Wi-Fi 後，以瀏覽器顯示中文狀態、庫存與借還紀錄。無須 OLED、手機 App、SIM 卡或外部路由器。

## 材料

必備：NodeMCU ESP32、RC522、13.56MHz 相容卡／標籤（至少一張使用者、一張物品）、USB 資料線、杜邦線與合適電源。使用 LY011B 電磁鐵時，依下方繼電器接法及模組額定值連接。

另外需要：可連 Wi-Fi 的手機、通電解鎖的低壓直流電鎖、符合電鎖額定電壓與電流的獨立電源。若使用斷電解鎖的磁力鎖，不能直接沿用本程式與 NO 接法。

## 接線（使用 GPIO 編號，依板上 IO / GPIO 標示）

關電後接線。以下只適用經典 ESP32 的 NodeMCU-32S / ESP32-WROOM，ESP8266、ESP32-C3、S3 不可照抄。

| RC522 腳位 | ESP32 腳位 | 說明 |
|---|---|---|
| 3.3V | 3V3 | **不可接 5V** |
| GND | GND | 共地 |
| SDA / SS | GPIO5 | SPI 晶片選擇，並非 I²C SDA |
| SCK | GPIO18 | SPI clock |
| MOSI | GPIO23 | SPI MOSI |
| MISO | GPIO19 | SPI MISO |
| RST | GPIO27 | reset |
| IRQ | 不接 | 此程式不用 |

| 繼電器模組腳位 | 接法 |
|---|---|
| IN / SIG | GPIO26，前提是模組輸入可直接接受 3.3V 且不向 GPIO 回灌 5V |
| GND | ESP32 GND（一般非隔離控制模組） |
| VCC | 依模組額定電壓接電源；常見為獨立穩壓 5V，**不可把線圈負載接到 ESP32 3V3** |

GPIO26 在尚未設定觸發極性時維持輸入。使用下方的 `relay_config` 指令設定門鎖。確認模組的輸入電路能在 ESP32 重置期間維持關閉，必要時依觸發極性配置適合的外部上拉或下拉。

低壓直流電鎖示例（僅適用「通電解鎖」電鎖）：電鎖電源正極 → COM；NO → 電鎖正極；電鎖負極 → 電鎖電源負極。依鎖廠資料加反向續流二極體／抑制器（普通 DC 線圈二極體陰極接正極），並確認接點與電源額定值。接點側與控制側分開，電鎖電流不要經 ESP32 板。先只聽繼電器動作測試，不接市電；吸合只代表程式成功，未安裝門磁／重量感測器，不能驗證真的取走、放回或關門。

| 選配單片 OLED（手機版不用接） | ESP32 |
|---|---|
| VCC | 3V3（確認模組支援 3.3V） |
| GND | GND |
| SDA | GPIO21 |
| SCL | GPIO22 |

單片 OLED 使用 **0x3C**。如果模組位址是 0x3D，修改 `include/Config.h` 的 `OLED_ADDRESS`。目前預設停用 OLED，手機版不接這四條線，也不需 U8g2。若未來加回 OLED，可用 `single-oled` 編譯環境，或在 Arduino IDE 將 `ENABLE_OLED` 改為 1 並安裝 U8g2 2.36.2。SH1106、TFT、1602A 平行 LCD 需更換驅動，不能直接套用。

### WS2812B 燈條接線

斷開 USB 和外接 5V，再拆下原本的紅綠 LED。GPIO32 改作資料輸出，GPIO33 不需接。用燈條印的 DIN（或 DI）那端，DOUT 留空。

- 燈條 5V 接外接穩壓 5V；燈條 GND 直接接電源負極。ESP32 GND 與燈條電源共地，ESP32 仍由 USB 供電。
- 使用 14 腳 74AHCT125 做電位轉換。GPIO32 接 2 腳（1A）；3 腳（1Y）經 330Ω 電阻接 DIN，電阻靠近燈條。
- 74AHCT125 的 14 腳接外接 5V，1 腳和 7 腳接 GND。未用的輸入 5、9、12 腳接 GND，4、10、13 腳接 5V，6、8、11 腳留空。建議在 14 與 7 腳附近並聯 0.1µF 去耦電容。
- 燈條 5V 和 GND 間建議加 500～1000µF（額定至少 6.3V）的電解電容，正腳接 5V。供電需符合實際燈珠數和用電量。若跟電磁鐵共用同一顆 5V 電源，燈條和電磁鐵的電源線各自回到電源端。
- Arduino IDE 專案的 Config.h 預設控制 200 顆、亮度 32／255。把 STATUS_PIXEL_COUNT 改成實際燈珠數；PlatformIO 使用 include/Config.h。

### 門鎖操作與接線

LY011B（5V／1A，通電縮回）由繼電器接點切換。USB 供電給 ESP32，穩壓 5V 電源供電給繼電器模組和電磁鐵；電源負極與 ESP32 GND 共地。繼電器接點和控制板電源依下表連接。

| 零件 | 接法 |
|---|---|
| WS2812B 5V 燈條 | GPIO32 經 74AHCT125 和 330Ω 接 DIN；5V 與 GND 接外接電源 |
| 繼電器模組 | IN → GPIO26，VCC → 外接 +5V，GND → 共地 |
| LY011B | 外接 +5V → COM，NO → 線圈正極，線圈負極 → 外接 GND；NC 留空 |
| 電磁鐵續流二極體（如 1N4001） | 並聯在線圈兩端。有環端接 NO／線圈正極，另一端接線圈負極／GND |
| 兩腳 TMBI2A05（5V 主動式） | 蜂鳴器 + 接外接 +5V、− 接 NPN C；NPN E 接 GND；GPIO25 經 1kΩ 接 NPN B，B 經 10kΩ 接 E；需共地 |

WS2812B 等待使用者卡時先熄滅 0.5 秒，再以彩虹呼吸燈提示；使用者辨識後，解鎖輸出開啟時亮綠色，輸出關閉後熄滅。借還出錯時閃紅 3 次，借還成功時閃綠 3 次，接著恢復目前狀態。NPN 驅動的蜂鳴器設定為 `BUZZER_PASSIVE=false`、`BUZZER_ACTIVE_LOW=false`。電磁鐵供電線直接走外接電源及驅動器，勿經 ESP32 或麵包板供電軌。

若改用繼電器模組：

- GPIO26 控制繼電器 IN，繼電器控制側 VCC 依模組額定供電，GND 與 ESP32 共地；僅限確認相容的模組。
- **電鎖電源 + → 繼電器 COM；NO → 電鎖 +；電鎖 − → 電鎖電源 −；NC 不接。** 電鎖使用獨立低壓直流電源，不由 ESP32 GPIO 或 3V3 供電。繼電器接點是乾接點時，電鎖側不需為了接點而與 ESP32 共地。
- 依電鎖廠商規格安裝線圈抑制器；普通直流線圈的續流二極體跨在電鎖兩端，陰極（有環端）接正極、陽極接負極。已有內建保護／特殊驅動的電鎖先查原廠接法。
- 使用者卡通過辨識且儲存正常才解鎖；未登錄卡、單獨刷物品卡、網頁切換模式及校時都不解鎖。物品卡只完成借還登記，不再次解鎖。
- `RELAY_MS=2500` 是 2.5 秒解鎖時間。ESP Timer 到時撤銷解鎖輸出，計時器建立／啟動失敗時拒絕解鎖。
- 解鎖期間再次刷合法使用者卡不延長窗口；先等輸出關閉，移開卡片再刷可重新解鎖。正常取放完應關門。
- 目前沒有門磁或鎖舌感測器，因此畫面只顯示「解鎖輸出 ON/OFF」，無法確認實際門開關或上鎖。若開門後未刷物品，庫存不會自動改變。
- 保留機械鑰匙／手動開啟方式。先確認門鎖與繼電器的型號、額定電壓、電流與觸發極性，再啟用輸出。

## Windows 安裝、編譯與上傳

### Arduino IDE：直接開啟，不用改檔名

1. GitHub「Code → Download ZIP」，解壓縮整份專案。
2. 開啟 `arduino/RfidLending/RfidLending.ino`。同資料夾中的 `Firmware.cpp`、`Config.h`、`Model.h`、`WebPage.h` 都要保留；主程式在 Firmware.cpp 分頁，設定在 Config.h 分頁。
3. Arduino IDE「檔案 → 偏好設定 → 額外的開發板管理員網址」加入：
   `https://espressif.github.io/arduino-esp32/package_esp32_index.json`
4. 開發板管理員搜尋 **esp32 by Espressif Systems**，安裝 **2.0.17**（與本專案 Arduino CI 相同版本），選 **NodeMCU-32S**。
5. 函式庫管理員安裝 **MFRC522 1.4.12** 、**ArduinoJson 7.2.1** 和 **Adafruit NeoPixel 1.15.2**。手機版本不需要 U8g2；WiFi、SPI、WebServer、Preferences 與 ESP Timer 已由 ESP32 開發板套件提供。
6. `Config.h` 已預設 `ENABLE_OLED=0`。先用 RC522 加手機測試讀卡與借還，門鎖輸出須設定觸發方式才會由韌體控制。
7. USB 資料線接 ESP32，選擇相應 COM 埠，按「驗證」再按「上傳」。若卡在 Connecting，按住 BOOT，開始寫入後放開。
8. 開啟序列監控視窗，**115200 baud、Newline／新增行**。若無輸出，按 ESP32 的 EN／RESET；若沒有 COM 埠，依板上 USB 晶片安裝 CP210x 或 CH340 官方驅動。

Wi-Fi 名稱與密碼是 ESP32 自建熱點的設定，不用填家裡的 Wi-Fi，也不用填手機 IP。你可先保留 `RFID-Lending` / `RFID2026demo`，分享展示前再改密碼（至少 8 個字元）。

### PlatformIO

開啟根目錄，安裝 PlatformIO IDE，使用 `nodemcu-32s` 環境。指令：`pio run -e nodemcu-32s`、`pio run -e nodemcu-32s -t upload`、`pio device monitor -b 115200`。此環境預設使用手機顯示，不需 OLED。

### 第一次要改哪些設定？

| 設定 | 開始測試時 |
|---|---|
| `ENABLE_OLED` | 已設 0，不需接 OLED |
| `AP_SSID` / `AP_PASSWORD` | 可先保留預設；這是 ESP32 發出的 Wi-Fi |
| RFID 腳位 | 照下列接線表接線就不用改 |
| 卡片 UID | 不寫死在程式；上傳後用序列埠登錄實際卡號 |

第一次確認繼電器觸發方式時，先切斷電磁鐵供電或拆開電磁鐵的 NO 接線，讓 ESP32 只控制繼電器模組。在 USB 序列監控視窗逐行送出所需指令：

```json
{"cmd":"relay_config","trigger":"low"}
{"cmd":"relay_config","trigger":"high"}
{"cmd":"relay_config","trigger":"off"}
```

`low` 是低電位觸發，`high` 是高電位觸發，`off` 讓 GPIO26 回到輸入模式。看到 `RELAY_SAVED` 後按 EN／RESET，新設定生效並在重啟後保留。極性不確定時，先選其中一種，只在電磁鐵斷開時測試。確認繼電器待機和重置時都保持釋放，刷已登錄的使用者卡時才吸合約 2.5 秒，再斷電接回電磁鐵。若待機時持續吸合，改用另一種極性再測試。



## 手機與電腦的本機網頁

連上借還箱的 **RFID-Lending** Wi-Fi 後，用瀏覽器開啟 **http://192.168.4.1**。頁面由 ESP32 提供，無需網際網路。

上方顯示目前模式、刷卡提示與庫存。可以用品名、分類、借用人或 UID 搜尋物品，再往下查看最近借還與使用者額度。小螢幕用卡片顯示物品，寬螢幕用表格顯示。

## 第一次登錄與操作

1. 序列監控輸出 RC522 detected。將卡片靠近 RC522，記下 `UID: A1B2C3D4`。移開後才刷下一張；同 UID 2 秒內忽略。卡片先登錄才能借還。
2. 將序列監控設為換行結尾（Newline）；送出以下 JSON，**UID 範例必須換成你實際卡片 UID**，不要含空格或冒號。

```json
{"cmd":"user","uid":"A1B2C3D4","name":"陳小明","quota":3}
```

再刷物品標籤取得 UID，登錄：

```json
{"cmd":"item","uid":"11223344","name":"無線耳機 A","category":"耳機"}
```

支援 4、7、10-byte UID（8、14、20 個十六進位字元）。名稱／分類最多 48 UTF-8 bytes。登錄成功回覆 `REGISTERED`。

3. 手機或電腦連到 ESP32 Wi-Fi **RFID-Lending**，初始密碼 **RFID2026demo**（以你修改後設定為準）。沒有網際網路是正常的，選擇保持連線／仍然使用此網路。手機若自動切回行動網路，暫時關閉行動數據再測試。
4. 在瀏覽器網址列輸入 **http://192.168.4.1**（不是搜尋關鍵字，不用 HTTPS），按「同步本機時間」，確認本機日期正確。
5. 選「借出模式」，刷使用者卡，再刷物品卡。啟用門鎖輸出後，合法使用者卡會先解鎖；開門後刷物品，借出成功時庫存減少，物品卡不會再次觸發解鎖。
6. 歸還時選「歸還模式」，原使用者刷卡，再刷同件物品。成功後額度與庫存恢復。

也可從 USB 切換模式與匯出資料：

```json
{"cmd":"mode","value":"return"}
{"cmd":"mode","value":"borrow"}
{"cmd":"cancel"}
{"cmd":"status"}
{"cmd":"delete","uid":"11223344"}
```

`delete` 依 UID 刪除已歸還的物品或沒有未還物品的使用者，成功時回覆 `DELETED`。歷史紀錄會保留，刪除後可以重新登錄該 UID。

`status` 輸出 JSON，可複製保存備份。目前沒有匯入 API；清除 NVS／整片擦除會移除登錄與借用紀錄，操作前先備份，正常更新韌體通常不清 NVS。

## 展示與限制

- 這是教學展示原型：UID 可以被複製，不能當高安全門禁；同一 Wi-Fi 內可讀借用人資料並切換模式／設定裝置時間。管理登錄只開 USB。請用測試姓名與獨立 Wi-Fi，勿接到公開網路。
- 未使用外部 RTC，也不連網校時；時間來自瀏覽器手動同步，裝置可被調時。若需要可信時間與跨斷電離線計時，增加 DS3231 或實作 NTP。
- 紀錄保存最近 20 筆，早期紀錄會覆蓋；同名使用者請用不同名稱，紀錄顯示名稱而非完整使用者 UID。未同步時的開機秒數無法比較不同開機週期。
- 使用者刷卡解鎖，物品借出／歸還只改資料，不判斷物品真正位置；金屬物品使用適合的抗金屬標籤並實測距離。
- 同一箱內的所有已登錄使用者均可開門，借用額度與歸還權限只限制登記，無法實體隔離其他人的物品。
- 不附虛構卡號資料；需要至少 2 張實際卡才能完成一次端到端測試。

## 驗證

`g++ -std=c++11 -Wall -Wextra -Werror -Iinclude test/model_test.cpp -o model-test` 後執行，檢查額度、UID 衝突、重複借出、歸還權限與日期。

GitHub Actions 會執行邏輯測試並以 PlatformIO 編譯手機顯示版本，並另用 Arduino CLI + ESP32 2.0.17 實際編譯可直接開啟的 Arduino sketch，成功後在該次 Actions 的 Artifacts 提供 `esp32-firmware`。其中 `firmware.bin` 是 app 分割區映像，**不可直接從位址 0x0 寫入**；建議用 PlatformIO Upload 完整上傳。

硬體尚需依 [驗收清單](docs/acceptance.md) 測試。編譯通過不代表 RC522、手機連線、繼電器與電鎖已實機驗證。

維護者修改 src 或 include 後，執行 `python tools/export_arduino.py` 同步 Arduino sketch；CI 會檢查是否過期。使用 Arduino IDE 的同學直接修改 sketch 資料夾中的 Config.h 即可。

## 參考

- [MFRC522 函式庫與電壓說明](https://github.com/miguelbalboa/rfid)
- [Espressif Wi-Fi API](https://docs.espressif.com/projects/arduino-esp32/en/latest/api/wifi.html)
- [ESP32 datasheet](https://documentation.espressif.com/esp32_datasheet_en.html)
- [U8g2](https://github.com/olikraus/u8g2)

舊版 OLED 概念圖不代表目前手機版；目前硬體配置以本接線表為準。
