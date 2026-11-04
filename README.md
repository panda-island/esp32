# ESP32 RFID 智慧物品借還整理箱

以 **NodeMCU-32S / ESP32-WROOM-32 + RC522 + 繼電器模組** 製作的專題原型。操作：選借出／歸還模式 → 刷使用者卡 → 刷物品卡 → 儲存紀錄 → 繼電器吸合 2 秒。成功一次後清除身分，每次借還都需重新刷使用者卡。30 秒未完成操作則逾時。

## 已實作

- USB 序列埠登錄使用者與物品；UID 不可重複，也不可同時作為使用者與物品。
- 最多 20 位使用者、50 件物品；每人可設定 1～20 件借用上限。
- 每件物品一個標籤；分類統計剩餘量／總量，例如耳機 7/10 需登錄 10 個獨立耳機標籤。
- 明確選擇借出或歸還，避免重複刷卡變成誤歸還。歸還需原借用人刷卡。
- 中文離線網頁：狀態、最後 UID、庫存、借用人、應還時間、額度、最近 20 筆成功紀錄。
- NVS 以單一 JSON key 保存使用者、物品借用狀態與最近紀錄；儲存失敗不觸發繼電器，RAM 狀態還原。載入資料異常時停止借還。
- 預設借期 7 天；透過網頁同步瀏覽裝置的時間。斷電後需重新同步，既有應還日期仍保留；未同步的新借用日期顯示「—」，之後同步不會補填。
- 可選兩片 SSD1306 128×64 I²C OLED（0x3C / 0x3D）。OLED 顯示英文狀態／UID／統計，完整中文姓名與物品資料在網頁。

## 材料

必備：NodeMCU ESP32、RC522、13.56MHz 相容卡／標籤（至少一張使用者、一張物品）、**3.3V 邏輯相容且內建驅動與續流保護的繼電器模組**、USB 資料線、杜邦線與合適電源。裸繼電器不能直接接 GPIO。

選配：兩片可設定不同位址的 SSD1306 I²C OLED；實際電鎖及其獨立低壓直流電源。現有 RC522 與繼電器不等於已具備雙實體螢幕。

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

`include/Config.h` 預設 `RELAY_ENABLED=false`。先查看模組標示／資料表，確認驅動與電壓後改為 `true`。預設 `RELAY_ACTIVE_LOW=true`，若為高電位觸發改為 `false`。控制 GPIO 上電重置期間為高阻抗，需依觸發極性配置外部拉高至 **3.3V** 或拉低，使驅動輸入維持關閉；不能只靠程式保證開機不誤動作。無法確認的 5V 輸入模組需使用合適的電位轉換／電晶體驅動，不能直接接 IN。

低壓直流電鎖示例（僅適用「通電解鎖」電鎖）：電鎖電源正極 → COM；NO → 電鎖正極；電鎖負極 → 電鎖電源負極。依鎖廠資料加反向續流二極體／抑制器（普通 DC 線圈二極體陰極接正極），並確認接點與電源額定值。接點側與控制側分開，電鎖電流不要經 ESP32 板。先只聽繼電器動作測試，不接市電；吸合只代表程式成功，未安裝門磁／重量感測器，不能驗證真的取走、放回或關門。

| 選配 OLED（兩片） | ESP32 |
|---|---|
| VCC | 3V3（確認模組支援 3.3V） |
| GND | GND |
| SDA | GPIO21 |
| SCL | GPIO22 |

兩片並接同一 I²C，位址分別為 **0x3C、0x3D**。兩片若皆固定 0x3C 會衝突，需改位址、加 I²C 多工器並改程式，或改成另一匯流排。SH1106、TFT、1602A 平行 LCD 不能直接套用此驅動。預設不啟用 OLED，無螢幕可照常用。

## Windows 安裝、編譯與上傳

建議 VS Code + PlatformIO IDE：

1. 從 GitHub「Code → Download ZIP」下載並解壓，使用 VS Code 開啟包含 `platformio.ini` 的資料夾。
2. 安裝 PlatformIO IDE 擴充功能，等待工具與函式庫下載完成。
3. 確認 `include/Config.h` 的腳位與繼電器設定，修改 Wi-Fi 密碼。
4. USB 接 ESP32，在 PlatformIO 選 **nodemcu-32s** 環境，按 Build，再按 Upload。若卡在連線，依板子需要在 Connecting 時按住 BOOT，開始寫入後放開。
5. 開啟 Serial Monitor，115200 baud。若沒有 COM 埠，依板上 USB 晶片安裝 CP210x 或 CH340 官方驅動，並確認 USB 線可以傳資料。
6. 雙 OLED 使用 **dual-oled** 環境，上傳前先確認 SSD1306 型號與位址。

命令列：`pio run -e nodemcu-32s`；`pio run -e nodemcu-32s -t upload`；`pio device monitor -b 115200`。若不想安裝 VS Code，也可先安裝 Python 與 PlatformIO，再使用以上命令。

此專案是 PlatformIO 結構，不能直接把 `main.cpp` 當作 `.ino` 打開。若使用 Arduino IDE：新建資料夾 `RfidLending`，將 `src/main.cpp` 內容複製成 `RfidLending.ino`，將 `include/` 內三個 `.h` 複製到同資料夾；安裝 Espressif 的 ESP32 board package，選 NodeMCU-32S；安裝 MFRC522 1.4.12、ArduinoJson 7.2.1，以及啟用 OLED 時的 U8g2 2.36.2。此路徑需自行編譯確認；CI 使用下述固定 PlatformIO 組合。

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

支援 4、7、10-byte UID（8、14、20 個十六進位字元）。名稱／分類最多 48 UTF-8 bytes。登錄成功回覆 `REGISTERED`。登錄目前是新增，不提供刪除／改名，避免誤刪借用關係。

3. 手機或電腦連到 ESP32 Wi-Fi **RFID-Lending**，初始密碼 **RFID2026demo**（以你修改後設定為準）。沒有網際網路是正常的，選擇保持連線。
4. 開啟 **http://192.168.4.1**，按「同步本機時間」，確認本機日期正確。
5. 選「借出模式」，刷使用者卡，再刷物品卡。成功時畫面顯示借出、庫存減少；只有已啟用繼電器才會吸合 2 秒。
6. 歸還時選「歸還模式」，原使用者刷卡，再刷同件物品。成功後額度與庫存恢復。

也可從 USB 切換模式與匯出資料：

```json
{"cmd":"mode","value":"return"}
{"cmd":"mode","value":"borrow"}
{"cmd":"cancel"}
{"cmd":"status"}
```

`status` 輸出 JSON，可複製保存備份。目前沒有匯入 API；清除 NVS／整片擦除會移除登錄與借用紀錄，操作前先備份，正常更新韌體通常不清 NVS。

## 展示與限制

- 這是教學展示原型：UID 可以被複製，不能當高安全門禁；同一 Wi-Fi 內可讀借用人資料並切換模式／設定裝置時間。管理登錄只開 USB。請用測試姓名與獨立 Wi-Fi，勿接到公開網路。
- 未使用外部 RTC，也不連網校時；時間來自瀏覽器手動同步，裝置可被調時。若需要可信時間與跨斷電離線計時，增加 DS3231 或實作 NTP。
- 紀錄保存最近 20 筆，早期紀錄會覆蓋；同名使用者請用不同名稱，紀錄顯示名稱而非完整使用者 UID。未同步時的開機秒數無法比較不同開機週期。
- 借出／歸還只改資料並輸出脈衝，不判斷物品真正位置；金屬物品使用適合的抗金屬標籤並實測距離。
- 不附虛構卡號資料；需要至少 2 張實際卡才能完成一次端到端測試。

## 驗證

`g++ -std=c++11 -Wall -Wextra -Werror -Iinclude test/model_test.cpp -o model-test` 後執行，檢查額度、UID 衝突、重複借出、歸還權限與日期。

GitHub Actions 會執行邏輯測試並以 PlatformIO 編譯一般與雙 OLED 兩種環境，成功後在該次 Actions 的 Artifacts 提供 `esp32-firmware`。其中 `firmware.bin` 是 app 分割區映像，**不可直接從位址 0x0 寫入**；建議用 PlatformIO Upload 完整上傳。

硬體尚需依 [驗收清單](docs/acceptance.md) 測試。編譯通過不代表 RC522、繼電器、螢幕與電鎖已實機驗證。

## 參考

- [MFRC522 函式庫與電壓說明](https://github.com/miguelbalboa/rfid)
- [Espressif Wi-Fi API](https://docs.espressif.com/projects/arduino-esp32/en/latest/api/wifi.html)
- [ESP32 datasheet](https://documentation.espressif.com/esp32_datasheet_en.html)
- [U8g2](https://github.com/olikraus/u8g2)
