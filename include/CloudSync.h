#pragma once

#include <Arduino.h>

#if __has_include("CloudSecrets.h")
#include "CloudSecrets.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include <new>
#include <time.h>
#include <utility>

namespace CloudSync {
static QueueHandle_t pending = nullptr;

static bool upload(const String& payload) {
  if (WiFi.status() != WL_CONNECTED || time(nullptr) < 1704067200) return false;
  WiFiClientSecure socket;
  socket.setCACert(RFID_CLOUD_CA);
  socket.setHandshakeTimeout(8);
  HTTPClient request;
  request.setConnectTimeout(5000);
  request.setTimeout(5000);
  if (!request.begin(socket, RFID_CLOUD_SNAPSHOT_URL)) return false;
  request.addHeader("Authorization", String("Bearer ") + RFID_CLOUD_WRITE_TOKEN);
  request.addHeader("Content-Type", "application/json");
  const int code = request.PUT(payload);
  request.end();
  Serial.printf("CLOUD_SYNC: %d\n", code);
  return code == 204;
}

static void worker(void*) {
  String* snapshot = nullptr;
  for (;;) {
    String* newer = nullptr;
    const TickType_t wait = snapshot ? pdMS_TO_TICKS(15000) : portMAX_DELAY;
    if (xQueueReceive(pending, &newer, wait) == pdTRUE) {
      delete snapshot;
      snapshot = newer;
    }
    if (snapshot && upload(*snapshot)) {
      delete snapshot;
      snapshot = nullptr;
    }
  }
}

static bool begin() {
  if (!String(RFID_CLOUD_SNAPSHOT_URL).startsWith("https://") ||
      strlen(RFID_CLOUD_WRITE_TOKEN) < 24 || !strstr(RFID_CLOUD_CA, "BEGIN CERTIFICATE")) {
    Serial.println("CLOUD_SYNC: invalid settings");
    return false;
  }
  pending = xQueueCreate(1, sizeof(String*));
  if (!pending) return false;
  if (xTaskCreate(worker, "rfid-cloud", 8192, nullptr, tskIDLE_PRIORITY + 1, nullptr) != pdPASS) {
    vQueueDelete(pending);
    pending = nullptr;
    return false;
  }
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
}
#endif
