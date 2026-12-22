#pragma once

#include <Arduino.h>
#include <string>
#include "Config.h"

namespace CloudSync {
struct Pairing {
  char id[33];
  uint32_t expires;
  char registrationName[49];
};

struct ModeCommand {
  char id[33];
  bool returning;
  uint32_t expires;
  char subject[65];
  char cancelSession[33];
};

struct OperationState {
  char status[32];
  bool returning;
  bool sessionActive;
  uint32_t sessionStartedAt;
  bool doorCounting;
  uint32_t doorOpenedAt;
  bool doorOpen;
  bool waitingForDoor;
  char sessionId[33];
  char sessionSubject[65];
  bool canRegister;
  char ack[33];
  bool applied;
  uint32_t revision;
};
}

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
#include <mbedtls/md.h>
#include <time.h>
#include <sys/time.h>
#include <utility>

namespace CloudSync {
static constexpr uint32_t OPERATION_POLL_MS = 2000;
static constexpr uint32_t OPERATION_CHANGE_MS = 300;
static constexpr uint32_t SNAPSHOT_RETRY_MS = 15000;
static constexpr uint32_t CARD_RETRY_MS = 1500;
static constexpr uint32_t COMMAND_POLL_MS = 1200;
static constexpr uint16_t CLOUD_TIMEOUT_MS = 3000;
static QueueHandle_t pending = nullptr;
static TaskHandle_t cloudWorkerTask = nullptr;
struct Card {
  char id[33];
  char uid[21];
  char name[49];
  char issue[33];
  const char* error;
  bool registration;
};
static QueueHandle_t pairingState = nullptr;
static QueueHandle_t pairingCard = nullptr;
static char submittedPairing[33]{};
static QueueHandle_t operationState = nullptr;
static QueueHandle_t operationCommand = nullptr;
static QueueHandle_t cardDeletion = nullptr;
static String pairingURL;
static String operationURL;
// The cloud task owns this connection. All requests target the same HTTPS origin.
static WiFiClientSecure cloudSocket;
static HTTPClient cloudHTTP;

static bool online() {
  return WiFi.status() == WL_CONNECTED && time(nullptr) >= 1704067200;
}

static int request(const String& url, const String* payload, String* response = nullptr) {
  if (!online()) return -1;
  if (!cloudHTTP.begin(cloudSocket, url)) return -1;
  cloudHTTP.addHeader("Authorization", String("Bearer ") + RFID_CLOUD_WRITE_TOKEN);
  if (payload) cloudHTTP.addHeader("Content-Type", "application/json");
  const uint32_t started = millis();
  const int code = payload ? cloudHTTP.PUT(*payload) : cloudHTTP.GET();
  if (response && code == 200 && cloudHTTP.getSize() >= 0 && cloudHTTP.getSize() <= 512) {
    *response = cloudHTTP.getString();
  }
  cloudHTTP.end();
  const uint32_t elapsed = millis() - started;
  if (code < 0 || elapsed >= 1200) {
    Serial.printf("CLOUD_HTTP: %s status=%d elapsed=%lu ms\n",
        url == operationURL ? "operation" : url == RFID_CLOUD_SNAPSHOT_URL ? "snapshot" : "pairing",
        code, static_cast<unsigned long>(elapsed));
  }
  return code;
}

static bool validID(const char* id) {
  return strlen(id) == 32 && strspn(id, "0123456789abcdef") == 32;
}

static void updatePairing(JsonVariantConst data) {
  static String acknowledged;
  Pairing state{};
  const char* id = data["id"] | "";
  if (validID(id)) {
    memcpy(state.id, id, sizeof(state.id));
    state.expires = data["expires"] | uint32_t(0);
    const char* registrationName = data["registrationName"] | "";
    if (strlen(registrationName) >= sizeof(state.registrationName)) return;
    strlcpy(state.registrationName, registrationName, sizeof(state.registrationName));
  }
  xQueueOverwrite(pairingState, &state);
  if (!state.id[0]) {
    acknowledged = "";
  } else if (acknowledged != state.id) {
    const String body = String("{\"id\":\"") + state.id + "\"}";
    if (request(pairingURL + "/armed", &body) == 204) acknowledged = state.id;
  }
}

static void pollOperation(const OperationState& state) {
  if (!online()) {
    updatePairing(JsonVariantConst());
    return;
  }
  const uint32_t nowMs = millis();
  const uint32_t age = nowMs - state.doorOpenedAt;
  const uint32_t doorMs = state.doorCounting && age < DOOR_OPEN_MS ? DOOR_OPEN_MS - age : 0;
  const uint32_t elapsed = nowMs - state.sessionStartedAt;
  const uint32_t limit = state.waitingForDoor ? RELAY_MS : DOOR_OPEN_MS;
  const uint32_t sessionMs = state.doorCounting ? doorMs : elapsed < limit ? limit - elapsed : 0;
  const uint32_t remaining = state.sessionActive ? (sessionMs + 999) / 1000 : 0;
  JsonDocument document;
  document["mode"] = state.returning ? "return" : "borrow";
  document["status"] = state.status;
  document["remaining"] = remaining;
  document["canRegister"] = state.canRegister;
  document["registrationSupported"] = true;
  document["cardDeletionSupported"] = true;
  document["doorOpen"] = state.doorOpen;
  document["waitingForDoor"] = state.waitingForDoor;
  if (state.doorCounting) {
    timeval clock{};
    gettimeofday(&clock, nullptr);
    document["doorRemaining"] = (doorMs + 999) / 1000;
    if (doorMs) document["doorDeadlineMs"] = int64_t(clock.tv_sec) * 1000 + clock.tv_usec / 1000 + doorMs;
  }
  if (remaining) {
    document["sessionUntil"] = static_cast<uint32_t>(time(nullptr)) + remaining;
    if (state.sessionSubject[0]) {
      document["sessionId"] = state.sessionId;
      document["sessionSubject"] = state.sessionSubject;
    }
  }
  if (state.ack[0]) {
    document["ack"] = state.ack;
    document["result"] = state.applied ? "applied" : "busy";
  }
  String payload, response;
  serializeJson(document, payload);
  const int code = request(operationURL, &payload, &response);
  document.clear();
  if (code == 200 && !deserializeJson(document, response)) {
    updatePairing(document["pairing"]);
    const char* id = document["command"]["id"] | "";
    const char* mode = document["command"]["mode"] | "";
    const char* cancelSession = document["command"]["cancelSession"] | "";
    const char* subject = document["command"]["subject"] | "";
    ModeCommand command{};
    const bool cancel = validID(cancelSession) && strlen(subject) == 64 &&
                        strspn(subject, "0123456789abcdef") == 64;
    if (validID(id) && (cancel || strcmp(mode, "return") == 0 || strcmp(mode, "borrow") == 0)) {
      memcpy(command.id, id, sizeof(command.id));
      command.returning = strcmp(mode, "return") == 0;
      command.expires = document["command"]["expires"] | uint32_t(0);
      if (cancel) {
        strlcpy(command.cancelSession, cancelSession, sizeof(command.cancelSession));
        strlcpy(command.subject, subject, sizeof(command.subject));
      }
    }
    xQueueOverwrite(operationCommand, &command);
    ModeCommand deletion{};
    strlcpy(deletion.subject, document["deletion"] | "", sizeof(deletion.subject));
    xQueueOverwrite(cardDeletion,&deletion);
  } else if (code == 404) {
    const int legacy = request(pairingURL + "/active", nullptr, &response);
    if (legacy == 204 || (legacy == 200 && !deserializeJson(document, response))) {
      updatePairing(document.as<JsonVariantConst>());
    }
  }
}

static void reportOperation(const OperationState& state) {
  if (operationState && xQueueOverwrite(operationState, &state) == pdPASS) {
    xTaskNotifyGive(cloudWorkerTask);
  }
}

static bool takeModeCommand(ModeCommand& command) {
  return operationCommand && xQueueReceive(operationCommand, &command, 0) == pdTRUE;
}

static void worker(void*) {
  cloudSocket.setCACert(RFID_CLOUD_CA);
  cloudSocket.setHandshakeTimeout(3);
  cloudHTTP.setReuse(true);
  cloudHTTP.setConnectTimeout(CLOUD_TIMEOUT_MS);
  cloudHTTP.setTimeout(CLOUD_TIMEOUT_MS);
  String* snapshot = nullptr;
  Card card{};
  uint32_t lastPoll = millis() - OPERATION_POLL_MS;
  uint32_t lastReportedRevision = 0;
  uint32_t lastUpload = millis() - SNAPSHOT_RETRY_MS;
  uint32_t lastCardAttempt = millis() - CARD_RETRY_MS;
  for (;;) {
    if (!online()) {
      cloudSocket.stop();
      updatePairing(JsonVariantConst());
      vTaskDelay(pdMS_TO_TICKS(250));
      continue;
    }
    if (!card.id[0] && xQueueReceive(pairingCard, &card, 0) == pdTRUE) {
      lastCardAttempt = millis() - CARD_RETRY_MS;
    }
    if (card.id[0] && millis() - lastCardAttempt >= CARD_RETRY_MS) {
      JsonDocument document;
      document["id"] = card.id;
      if (card.error) {
        document["error"] = card.error;
      } else {
        document["uid"] = card.uid;
        document["name"] = card.name;
        if (card.issue[0]) document["issue"] = card.issue;
        if (card.registration) document["registration"] = true;
      }
      String body;
      serializeJson(document, body);
      const int status = request(pairingURL + "/card", &body);
      lastCardAttempt = millis();
      Serial.printf("CLOUD_CARD_BINDING: %d\n", status);
      if (status == 204 || (status >= 400 && status < 500)) {
        card = {};
        lastPoll = millis() - OPERATION_POLL_MS;
      }
    }
    OperationState state{};
    const uint32_t pollElapsed = millis() - lastPoll;
    if (xQueuePeek(operationState, &state, 0) == pdTRUE &&
        (pollElapsed >= (state.sessionActive || state.doorOpen ? COMMAND_POLL_MS : OPERATION_POLL_MS) ||
         (state.revision != lastReportedRevision && pollElapsed >= OPERATION_CHANGE_MS))) {
      pollOperation(state);
      lastReportedRevision = state.revision;
      lastPoll = millis();
    }
    String* newer = nullptr;
    if (xQueueReceive(pending, &newer, 0) == pdTRUE) {
      delete snapshot;
      snapshot = newer;
      lastUpload = millis() - SNAPSHOT_RETRY_MS;
    }
    if (snapshot && online() && millis() - lastUpload >= SNAPSHOT_RETRY_MS) {
      const int status = request(RFID_CLOUD_SNAPSHOT_URL, snapshot);
      Serial.printf("CLOUD_SYNC: %d\n", status);
      lastUpload = millis();
      if (status == 204) {
        delete snapshot;
        snapshot = nullptr;
      }
    }
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(50));
  }
}

static bool begin() {
  const String snapshotURL = RFID_CLOUD_SNAPSHOT_URL;
  if (!snapshotURL.startsWith("https://") || !snapshotURL.endsWith("/snapshot") ||
      strlen(RFID_CLOUD_WRITE_TOKEN) < 24 || !strstr(RFID_CLOUD_CA, "BEGIN CERTIFICATE")) {
    Serial.println("CLOUD_SYNC: invalid settings");
    return false;
  }
  const String deviceURL = snapshotURL.substring(0, snapshotURL.length() - strlen("/snapshot"));
  pairingURL = deviceURL + "/pairing";
  operationURL = deviceURL + "/operation/reader";
  pending = xQueueCreate(1, sizeof(String*));
  pairingState = xQueueCreate(1, sizeof(Pairing));
  pairingCard = xQueueCreate(1, sizeof(Card));
  operationState = xQueueCreate(1, sizeof(OperationState));
  operationCommand = xQueueCreate(1, sizeof(ModeCommand));
  cardDeletion = xQueueCreate(1, sizeof(ModeCommand));
  if (!pending || !pairingState || !pairingCard || !operationState || !operationCommand || !cardDeletion ||
      xTaskCreate(worker, "rfid-cloud", 10240, nullptr, tskIDLE_PRIORITY + 1, &cloudWorkerTask) != pdPASS) {
    if (pending) vQueueDelete(pending);
    if (pairingState) vQueueDelete(pairingState);
    if (pairingCard) vQueueDelete(pairingCard);
    if (operationState) vQueueDelete(operationState);
    if (operationCommand) vQueueDelete(operationCommand);
    if (cardDeletion) vQueueDelete(cardDeletion);
    pending = nullptr;
    pairingState = nullptr;
    pairingCard = nullptr;
    operationState = nullptr;
    operationCommand = nullptr;
    cardDeletion = nullptr;
    return false;
  }
  return true;
}

static bool readPairing(Pairing& state) {
  return pairingState && online() && xQueuePeek(pairingState, &state, 0) == pdTRUE &&
         state.id[0] && time(nullptr) < state.expires;
}

static bool pairingActive() {
  Pairing state{};
  return readPairing(state);
}

static bool canSubmitCard(const Pairing& attempt) {
  return strcmp(submittedPairing, attempt.id) != 0 && uxQueueSpacesAvailable(pairingCard) > 0;
}

static bool submitCard(const Pairing& attempt, const String& uid, const char* name, const char* issue, const char* error = nullptr) {
  if (!canSubmitCard(attempt)) return false;
  Card card{};
  memcpy(card.id, attempt.id, sizeof(card.id));
  strlcpy(card.uid, uid.c_str(), sizeof(card.uid));
  strlcpy(card.name, name, sizeof(card.name));
  strlcpy(card.issue, issue, sizeof(card.issue));
  card.error = error;
  card.registration = attempt.registrationName[0] != '\0';
  if (xQueueSend(pairingCard, &card, 0) != pdTRUE) return false;
  xTaskNotifyGive(cloudWorkerTask);
  memcpy(submittedPairing, attempt.id, sizeof(submittedPairing));
  return true;
}

static bool takeCardDeletion(ModeCommand& identity) {
  return cardDeletion && xQueueReceive(cardDeletion,&identity,0)==pdTRUE && identity.subject[0];
}

static void operationSubject(const std::string& uid, const std::string& issue, char (&subject)[65]) {
  subject[0] = '\0';
  const std::string identity = issue.empty() ? uid : uid + ":" + issue;
  const auto* algorithm = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
  unsigned char mac[32];
  const auto* token = reinterpret_cast<const unsigned char*>(RFID_CLOUD_WRITE_TOKEN);
  if (mbedtls_md_hmac(algorithm, token, strlen(RFID_CLOUD_WRITE_TOKEN),
      reinterpret_cast<const unsigned char*>(identity.data()), identity.size(), mac) != 0) return;
  constexpr char hex[] = "0123456789abcdef";
  for (size_t i=0; i<sizeof(mac); ++i) {
    subject[i * 2] = hex[mac[i] >> 4];
    subject[i * 2 + 1] = hex[mac[i] & 15];
  }
  subject[64] = '\0';
}

static bool matchesSubject(const ModeCommand& mode, const std::string& uid, const std::string& issue) {
  char subject[65]{};
  operationSubject(uid, issue, subject);
  return subject[0] && strcmp(mode.subject, subject) == 0;
}

static bool enqueue(String&& payload) {
  if (!pending) return false;
  String* latest = new (std::nothrow) String(std::move(payload));
  if (!latest) return false;
  String* older = nullptr;
  if (xQueueReceive(pending, &older, 0) == pdTRUE) delete older;
  if (xQueueSend(pending, &latest, 0) == pdTRUE) {
    xTaskNotifyGive(cloudWorkerTask);
    return true;
  }
  delete latest;
  return false;
}
}
#else
namespace CloudSync {
inline bool begin() { return false; }
inline bool takeCardDeletion(ModeCommand&) { return false; }
inline bool matchesSubject(const ModeCommand&, const std::string&, const std::string&) { return false; }
inline void operationSubject(const std::string&, const std::string&, char (&)[65]) {}
inline bool enqueue(String&&) { return false; }
inline bool pairingActive() { return false; }
inline bool readPairing(Pairing&) { return false; }
inline bool canSubmitCard(const Pairing&) { return false; }
inline bool submitCard(const Pairing&, const String&, const char*, const char*, const char* = nullptr) { return false; }
inline void reportOperation(const OperationState&) {}
inline bool takeModeCommand(ModeCommand&) { return false; }
}
#endif
