# 蜂鳴器版接線與替換步驟

此版本保留手機螢幕、GitHub Pages 連線及門鎖流程，新增「讀到卡片短叫一聲」。合法／未登錄卡都會叫，表示成功讀取 UID，並不代表借還成功。卡片保持靠近不會持續叫；相同 UID 在 2 秒內重複讀取會忽略。聲音長度預設 100ms。

## 接線：三腳主動式蜂鳴器模組（需內建驅動，支援 3.3V 供電與訊號）

| 蜂鳴器模組 | NodeMCU ESP32 |
|---|---|
| S / IN / SIG | GPIO25 |
| + / VCC | 3V3（只適用額定支援 3.3V 的模組） |
| - / GND | GND |

預設為高電位觸發。若模組規格寫低電位觸發，將 Config.h 的 BUZZER_ACTIVE_LOW 改成 true。5V 模組應依額定電壓另行供電，必須確認其輸入接受 3.3V 且不會向 GPIO 回灌 5V。

## 兩腳蜂鳴器

先確認主動／被動、額定電壓及電流，不能只靠腳數判斷。未知電流的兩腳蜂鳴器不要直接由 GPIO 驅動。建議加 NPN 驅動：

- GPIO25 → 1kΩ 電阻 → NPN 的 B（基極）。
- NPN 的 E（射極）→ GND。
- NPN 的 C（集極）→ 蜂鳴器負極。
- 蜂鳴器正極 → 符合蜂鳴器額定電壓的電源正極（3.3V 款才用 3V3）。
- 蜂鳴器電源負極 → ESP32 GND，共地。
- B 與 E 之間加 10kΩ 電阻，使開機時保持關閉。
- 電磁式蜂鳴器依規格加續流二極體跨接蜂鳴器兩端：陰極（有環端）接正極，陽極接負極。壓電式依原廠建議處理。

可用與負載電流匹配的 NPN（例如 2N2222；不同封裝腳序不同，請看你那顆的資料表），或現成 3.3V 訊號相容的蜂鳴器驅動模組。

主動式蜂鳴器：保持 BUZZER_PASSIVE=false。
被動式蜂鳴器：將 BUZZER_PASSIVE 改成 true，使用 2400Hz tone() 發聲；此時忽略 BUZZER_ACTIVE_LOW，搭配高電位導通的驅動。這份程式沒有使用已變更的 ledcSetup/ledcAttachPin API。

## 程式設定

設定在 RfidLending/Config.h：

```cpp
constexpr int BUZZER_PIN=25;
constexpr bool BUZZER_ENABLED=true;
constexpr bool BUZZER_ACTIVE_LOW=false;
constexpr bool BUZZER_PASSIVE=false;
constexpr unsigned int BUZZER_HZ=2400;
constexpr unsigned long BUZZER_MS=100;
```

GPIO25 為蜂鳴器，GPIO26 仍為門鎖繼電器。門鎖輸出預設 RELAY_ENABLED=false，確認硬體後才啟用。ENABLE_OLED=0，使用手機網頁。

## 替換、上傳與測試

1. 將 ZIP 解壓縮到一個新的資料夾，例如桌面的 RFID_Buzzer_Package；不要覆蓋或混進舊的 src 資料夾。
2. 開啟裡面的 RfidLending/RfidLending.ino；保留同層的 Firmware.cpp、Config.h、Model.h、WebPage.h。
3. RfidLending.ino 只有註解是正常的，主程式在 Firmware.cpp。不要將完整主程式再貼進 .ino，也不要另外放 main.cpp，以免 multiple definition。
4. 開發板選 NodeMCU-32S；安裝 MFRC522 1.4.12、ArduinoJson 7.2.1。Arduino CI 使用 ESP32 開發板套件 2.0.17；手機版不用 U8g2。
5. 先斷電接蜂鳴器，再 USB 接電腦，按驗證與上傳。Config.h 只修改你確認過的蜂鳴器類型與觸發方式。
6. 序列埠 115200 baud；靠近卡片，應聽到一聲約 0.1 秒的提示，序列埠顯示 UID。移開卡片，等超過 2 秒再刷同張卡，應再次叫一聲。
7. 測試使用者卡、物品卡、未登錄卡皆有提示；借還仍依原本規則處理。切換網頁模式、校時或輸入登錄 JSON 不會叫。
8. 手機網站：https://panda-island.github.io/rfid/；也可連 RFID-Lending Wi-Fi（預設密碼 RFID2026demo）並開 http://192.168.4.1。

上傳通常保留 NVS 卡片與借還資料；不要啟用 Erase All Flash／整片清除。若你曾自行改 Wi-Fi 密碼、腳位或啟用門鎖，先把舊 Config.h 備份，再將必要設定合併進新 Config.h。

編譯成功不代表你的蜂鳴器已實機測試；若不確定是哪一種，提供正反面照片再確認接法。
