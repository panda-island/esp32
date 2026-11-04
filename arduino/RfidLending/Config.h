#pragma once
// NodeMCU-32S / classic ESP32-WROOM (not ESP8266 or ESP32-C3)
constexpr int RFID_SS=5, RFID_RST=27, RFID_SCK=18, RFID_MISO=19, RFID_MOSI=23;
constexpr int RELAY_PIN=26;
// Active buzzer DRIVER/module signal. Never drive an unknown bare buzzer directly.
constexpr int BUZZER_PIN=25;
constexpr bool BUZZER_ENABLED=true;
constexpr bool BUZZER_ACTIVE_LOW=false;
constexpr bool BUZZER_PASSIVE=false; // true only for a passive buzzer
constexpr unsigned int BUZZER_HZ=2400;
constexpr unsigned long BUZZER_MS=100;
constexpr bool RELAY_ACTIVE_LOW=true;
// Enable only after confirming a 3.3V-compatible relay driver and its polarity.
constexpr bool RELAY_ENABLED=false;
constexpr unsigned long RELAY_MS=5000, SESSION_MS=30000, REPEAT_MS=2000;
constexpr int LOAN_DAYS=7;
constexpr char AP_SSID[]="RFID-Lending";
constexpr char AP_PASSWORD[]="RFID2026demo"; // change before sharing
#ifndef ENABLE_OLED
#define ENABLE_OLED 0 // phone web display; no OLED required
#endif

constexpr uint8_t OLED_ADDRESS=0x3C; // 7-bit SSD1306 address

// Only this public dashboard origin may read/control the local device via CORS.
constexpr char DASHBOARD_ORIGIN[]="https://panda-island.github.io";
