#pragma once
// NodeMCU-32S / classic ESP32-WROOM (not ESP8266 or ESP32-C3)
constexpr int RFID_SS=5, RFID_RST=27, RFID_SCK=18, RFID_MISO=19, RFID_MOSI=23;
constexpr int RELAY_PIN=26;
constexpr bool DOOR_SENSOR_ENABLED = true;
constexpr int DOOR_SENSOR_PIN = 33;
constexpr bool DOOR_CLOSED_LOW = true; // Magnet next to the switch closes the contact.
constexpr uint32_t DOOR_DEBOUNCE_MS = 50;
constexpr uint32_t DOOR_ALARM_MS = 60000;
constexpr uint32_t DOOR_OPEN_MS = 30000;
constexpr uint32_t DOOR_WARNING_MS = 5000;
constexpr uint32_t DOOR_ALARM_DELAY_MS = 5000;
constexpr uint32_t IDLE_MESSAGE_MS = 4000;
constexpr int STATUS_PIXEL_PIN = 32;
constexpr uint16_t STATUS_PIXEL_COUNT = 5; // Default for the strip fitted to this box.
constexpr char STATUS_PIXEL_COUNT_KEY[] = "pixel_count_v2"; // Reset the old count for the new strip.
constexpr uint8_t STATUS_PIXEL_BRIGHTNESS = 32; // 0 to 255
// Active buzzer DRIVER/module signal. Never drive an unknown bare buzzer directly.
constexpr int BUZZER_PIN=25;
constexpr bool BUZZER_ENABLED=true;
constexpr bool BUZZER_ACTIVE_LOW=false; // NPN low-side driver
constexpr bool BUZZER_PASSIVE=false; // true only for a passive buzzer
constexpr unsigned int BUZZER_HZ=2400;
constexpr unsigned long BUZZER_MS=100;
constexpr unsigned long RELAY_MS=2000, REPEAT_MS=2000, SESSION_MS=30000;
constexpr char AP_SSID[]="RFID-Lending";
constexpr char AP_PASSWORD[]="RFID2026demo"; // change before sharing
#ifndef ENABLE_OLED
#define ENABLE_OLED 0 // phone web display; no OLED required
#endif

constexpr uint8_t OLED_ADDRESS=0x3C; // 7-bit SSD1306 address

// Only this public dashboard origin may read/control the local device via CORS.
constexpr char DASHBOARD_ORIGIN[]="https://panda-island.github.io";
