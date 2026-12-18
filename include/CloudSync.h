#pragma once

#include <Arduino.h>

#if __has_include("CloudSecrets.h")
#include "CloudSecrets.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include <new>
#include <time.h>
#include <utility>

namespace CloudSync {
static QueueHandle_t pending = nullptr;
struct Pairing {
  char id[33];
  uint32_t expires;
};
struct Card {
  char id[33];
  char uid[21];
  char name[49];
};
static QueueHandle_t pairingState = nullptr;
static QueueHandle_t pairingCard = nullptr;
static String pairingURL;

static bool online() {
  return WiFi.status() == WL_CONNECTED && time(nullptr) >= 1704067200;
}

static int request(const String& url, const String* payload, String* response = nullptr) {
  if (!online()) return -1;
  WiFiClientSecure socket;
  socket.setCACert(RFID_CLOUD_CA);
  socket.setHandshakeTimeout(8);
  HTTPClient http;
  http.setConnectTimeout(5000);
  http.setTimeout(5000);
  if (!http.begin(socket, url)) return -1;
  http.addHeader("Authorization", String("Bearer ") + RFID_CLOUD_WRITE_TOKEN);
  if (payload) http.addHeader("Content-Type", "application/json");
  const int code = payload ? http.PUT(*payload) : http.GET();
  if (response && code == 200 && http.getSize() >= 0 && http.getSize() <= 256) *response = http.getString();
  http.end();
  return code;
}

static void pollPairing() {
  static String acknowledged;
  Pairing state{};
  if (online()) {
    String body;
    const int code = request(pairingURL + "/active", nullptr, &body);
    JsonDocument document;
    if (code == 200 && !deserializeJson(document, body)) {
      const char* id = document["id"] | "";
      if (strlen(id) == 32 && strspn(id, "0123456789abcdef") == 32) {
        memcpy(state.id, id, sizeof(state.id));
        state.expires = document["expires"] | uint32_t(0);
      }
    } else if (code != 204) {
      return;
    }
  }
  xQueueOverwrite(pairingState, &state);
  if (!state.id[0]) {
    acknowledged = "";
  } else if (acknowledged != state.id) {
    const String body = String("{\"id\":\"") + state.id + "\"}";
    if (request(pairingURL + "/armed", &body) == 204) acknowledged = state.id;
  }
}

static void worker(void*) {
  String* snapshot = nullptr;
  Card card{};
  uint32_t lastPoll = millis() - 5000;
  uint32_t lastUpload = millis() - 15000;
  for (;;) {
    if (!card.id[0]) xQueueReceive(pairingCard, &card, 0);
    if (card.id[0] && online()) {
      JsonDocument document;
      document["id"] = card.id;
      document["uid"] = card.uid;
      document["name"] = card.name;
      String body;
      serializeJson(document, body);
      const int status = request(pairingURL + "/card", &body);
      Serial.printf("CLOUD_CARD_BINDING: %d\n", status);
      if (status == 204 || (status >= 400 && status < 500)) {
        card = {};
        lastPoll = millis() - 5000;
      } else {
        vTaskDelay(pdMS_TO_TICKS(1500));
      }
    }
    if (millis() - lastPoll >= 5000) {
      pollPairing();
      lastPoll = millis();
    }
    String* newer = nullptr;
    if (xQueueReceive(pending, &newer, pdMS_TO_TICKS(250)) == pdTRUE) {
      delete snapshot;
      snapshot = newer;
      lastUpload = millis() - 15000;
    }
    if (snapshot && online() && millis() - lastUpload >= 15000) {
      const int status = request(RFID_CLOUD_SNAPSHOT_URL, snapshot);
      Serial.printf("CLOUD_SYNC: %d\n", status);
      lastUpload = millis();
      if (status == 204) {
        delete snapshot;
        snapshot = nullptr;
      }
    }
  }
}

static bool begin() {
  const String snapshotURL = RFID_CLOUD_SNAPSHOT_URL;
  if (!snapshotURL.startsWith("https://") || !snapshotURL.endsWith("/snapshot") ||
      strlen(RFID_CLOUD_WRITE_TOKEN) < 24 || !strstr(RFID_CLOUD_CA, "BEGIN CERTIFICATE")) {
    Serial.println("CLOUD_SYNC: invalid settings");
    return false;
  }
  pairingURL = snapshotURL.substring(0, snapshotURL.length() - strlen("/snapshot")) + "/pairing";
  pending = xQueueCreate(1, sizeof(String*));
  pairingState = xQueueCreate(1, sizeof(Pairing));
  pairingCard = xQueueCreate(1, sizeof(Card));
  if (!pending || !pairingState || !pairingCard ||
      xTaskCreate(worker, "rfid-cloud", 10240, nullptr, tskIDLE_PRIORITY + 1, nullptr) != pdPASS) {
    if (pending) vQueueDelete(pending);
    if (pairingState) vQueueDelete(pairingState);
    if (pairingCard) vQueueDelete(pairingCard);
    pending = nullptr;
    pairingState = nullptr;
    pairingCard = nullptr;
    return false;
  }
  return true;
}

static bool pairingActive() {
  Pairing state{};
  return pairingState && online() && xQueuePeek(pairingState, &state, 0) == pdTRUE &&
         state.id[0] && time(nullptr) < state.expires;
}

static bool submitCard(const String& uid, const char* name) {
  static char submitted[33]{};
  Pairing state{};
  if (!pairingState || !online() || xQueuePeek(pairingState, &state, 0) != pdTRUE ||
      !state.id[0] || time(nullptr) >= state.expires || strcmp(submitted, state.id) == 0) return false;
  Card card{};
  memcpy(card.id, state.id, sizeof(card.id));
  strlcpy(card.uid, uid.c_str(), sizeof(card.uid));
  strlcpy(card.name, name, sizeof(card.name));
  if (xQueueSend(pairingCard, &card, 0) != pdTRUE) return false;
  memcpy(submitted, state.id, sizeof(submitted));
  return true;
}

static bool enqueue(String&& payload) {
  if (!pending) return false;
  String* latest = new (std::nothrow) String(std::move(payload));
  if (!latest) return false;
  String* older = nullptr;
  if (xQueueReceive(pending, &older, 0) == pdTRUE) delete older;
  if (xQueueSend(pending, &latest, 0) == pdTRUE) return true;
  delete latest;
  return false;
}
}
#else
namespace CloudSync {
inline bool begin() { return false; }
inline bool enqueue(String&&) { return false; }
inline bool pairingActive() { return false; }
inline bool submitCard(const String&, const char*) { return false; }
}
#endif
