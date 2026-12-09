# 蜂鳴器接線與測試

GPIO25 在 RFID 讀到卡片時讓主動式蜂鳴器短叫 100ms。合法卡和未登錄卡都會提示，這只表示讀到 UID，不代表借還成功。相同 UID 在 2 秒內重複讀取會忽略。

## 兩腳 5V TMBI2A05：使用 NPN 驅動

蜂鳴器不可直接接 ESP32 GPIO。適用 NPN（例如 S9013、2N2222；依該顆資料表確認腳序）：

- 蜂鳴器正極接外接 +5V，負極接 NPN 的 C（集極）。
- NPN 的 E（射極）接 GND。
- GPIO25 經 1kΩ 電阻接 NPN 的 B（基極）。
- NPN 的 B 與 E 之間接 10kΩ 電阻，讓開機時保持關閉。
- 外接 5V 電源 GND 與 ESP32 GND 共地。

這個 NPN 低側接法是 GPIO25 高電位叫、低電位停止，設定為主動式、非低電位觸發。S9012 是 PNP，不能直接代替 NPN：若 S9012 的 E 接 5V、B 經電阻接 ESP32，ESP32 的 3.3V 高電位不足以可靠關閉它，還可能讓 5V 流入 GPIO。手上只有 S9012 時，先不要照這種接法上電；需要另備 NPN，或改用明確支援 3.3V 控制訊號的蜂鳴器模組。

## 程式設定

Arduino IDE 專案同資料夾的 Config.h 應設定如下：

```cpp
constexpr int BUZZER_PIN=25;
constexpr bool BUZZER_ENABLED=true;
constexpr bool BUZZER_ACTIVE_LOW=false; // NPN 低側驅動：高電位叫
constexpr bool BUZZER_PASSIVE=false; // TMBI2A05 主動式
constexpr unsigned long BUZZER_MS=100;
```

上傳後用序列監控視窗 115200 baud 刷卡確認。等待超過 2 秒再刷相同卡，應再次短叫。蜂鳴器的 5V 由外接電源供應，不可接到 ESP32 GPIO。
