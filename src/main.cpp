#include <Arduino.h>
#include <Adafruit_NeoPixel.h>
#include <SPI.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <LittleFS.h>
#include <esp_sntp.h>
#include <esp_partition.h>
#include <ArduinoJson.h>
#include <time.h>
#include <sys/time.h>
#include <esp_timer.h>
#include <esp_system.h>
#include <driver/gpio.h>
#include <atomic>
#include <freertos/semphr.h>
#include "Config.h"
#include "DoorMonitor.h"
#include "Model.h"
#include "WebPage.h"
#include "CloudSync.h"
#if ENABLE_OLED
#include <U8g2lib.h>
U8G2_SSD1306_128X64_NONAME_F_HW_I2C oled(U8G2_R0,U8X8_PIN_NONE,22,21);
#endif
#include <MFRC522.h>
MFRC522 reader(RFID_SS,RFID_RST);
const IPAddress setupIp(192, 168, 4, 1);
// Parse requests and send replies on a separate task. Only handlers use the state mutex.
SemaphoreHandle_t stateLock=nullptr;
std::atomic<bool> webNeedsStart{false};
class BoxWebServer : public WebServer {
 bool routeLocked=false;
 void unlockRoute() { if(routeLocked){routeLocked=false;xSemaphoreGive(stateLock);} }
 protected:
 size_t _currentClientWrite(const char* bytes,size_t length) override {
   unlockRoute();
   return WebServer::_currentClientWrite(bytes,length);
 }
 public:
 using WebServer::WebServer;
 bool route(std::function<bool()> next) {
   if(xSemaphoreTake(stateLock,pdMS_TO_TICKS(200))!=pdTRUE){
     send(503,"text/plain","Device busy");return true;
   }
   routeLocked=true;
   const bool handled=next();
   unlockRoute();
   return handled;
 }
};
BoxWebServer server(setupIp, 80);
Preferences prefs;
Preferences networkPrefs;
struct WiFiCredentials {
  char ssid[33];
  char password[64];
};
WiFiCredentials savedNetwork{}, trialNetwork{};
enum class WiFiPhase { Setup, Queued, Joining, Connected };
WiFiPhase wifiPhase = WiFiPhase::Setup;
constexpr uint32_t WIFI_CONNECT_MS = 15000;
constexpr uint32_t WIFI_RETRY_MS = 60000;
bool networkPrefsOk = false;
bool setupApOn = false;
bool saveTrialNetwork = false;
bool cloudEnabled = false;
bool cloudDirty = true;
uint32_t cloudQueuedAt = 0;
constexpr uint32_t CLOUD_REFRESH_MS = 300000;
constexpr uint32_t CLOUD_QUEUE_RETRY_MS = 1000;
uint32_t wifiPhaseAt = 0;
uint32_t apRetryAt = 0;
const char* wifiMessage = "請選擇借還箱要連線的 2.4 GHz Wi-Fi。";
Model model;
struct Event { std::string action,user,item; int64_t at; uint32_t uptime; std::string id,userUid,issue; };
std::vector<Event> events;
String inventoryCache;
bool inventoryCacheDirty=true;
std::string newEventId() {
 char id[33];
 snprintf(id,sizeof(id),"%08lx%08lx%08lx%08lx",
          static_cast<unsigned long>(esp_random()),static_cast<unsigned long>(esp_random()),
          static_cast<unsigned long>(esp_random()),static_cast<unsigned long>(esp_random()));
 return id;
}
String status="READY", activeUid, lastUid, lastScanUid, lastUserBeepUid, line;
bool returning=false, readerOk=false, storageOk=false;
std::atomic<bool> ntpReady{false};
bool relayConfigured = false;
DoorMonitor door;
bool relayActiveLow = false;
std::atomic<bool> relayOn{false};
std::atomic<bool> relayReleased{false};
bool readerRecoveryPending = false;
bool recoveringAfterRelease = false;
uint32_t readerRecoveryAt = 0;
constexpr uint32_t READER_SETTLE_MS = 150;
constexpr uint32_t USER_CARD_FEEDBACK_MS = RELAY_MS + 2500;
uint32_t lastUserBeepAt = 0;
bool userBeepRecorded = false;
esp_timer_handle_t lockTimer=nullptr;
esp_timer_handle_t buzzerTimer=nullptr;
uint32_t cardProbeAt=0;
uint8_t missingCardProbes=0;
uint32_t userScanAt=0;
char sessionId[33]{}, sessionSubject[65]{};
constexpr uint32_t CAPTURE_WINDOW_MS = 20000;
uint32_t captureStartedAt = 0;
bool captureArmed = false;
String capturedUid;
uint32_t captureRemainingMs() {
  if (!captureArmed) return 0;
  const uint32_t elapsed = millis() - captureStartedAt;
  return elapsed < CAPTURE_WINDOW_MS ? CAPTURE_WINDOW_MS - elapsed : 0;
}
uint32_t successFlashAt=0;
bool successFlashActive = false;
Adafruit_NeoPixel statusStrip(STATUS_PIXEL_COUNT, STATUS_PIXEL_PIN, NEO_GRB + NEO_KHZ800);
constexpr uint16_t MAX_STATUS_PIXELS = 1000;
uint16_t savedPixelCount = STATUS_PIXEL_COUNT;
constexpr uint32_t RED_ERROR_FLASH_MS = 200;
constexpr uint8_t RED_ERROR_FLASH_COUNT = 3;
uint32_t errorFlashAt = 0;
bool errorFlashActive = false;
bool timeoutFlash = false;
uint32_t statusChangedAt = 0;
bool waitingForDoor = false;
uint32_t sessionRemainingMs();
uint32_t doorRemainingMs();
const char* doorStatus();
int64_t epochNow(){time_t n=time(nullptr);return n>=1704067200 ? int64_t(n):0;}
void announce(const String& s) {
  status = s;
  statusChangedAt = millis();
  Serial.println(s);
  if (s == "LOCK_ERROR" || s == "STORAGE_ERROR" || s == "SAVE_FAILED" ||
      s == "UNKNOWN_CARD" || s == "UNKNOWN_ITEM" || s == "NO_USER" ||
      s == "NOT_BORROWED" || s == "WRONG_OWNER" || s == "UNAVAILABLE" ||
      s == "QUOTA_REACHED" || s == "TIMEOUT") {
    errorFlashAt = millis();
    errorFlashActive = true;
    timeoutFlash = s == "TIMEOUT";
  }
}
bool validUid(const String& s){if(s.length()!=8 && s.length()!=14 && s.length()!=20)return false;for(char c:s)if(!isxdigit(static_cast<unsigned char>(c)))return false;return true;}
bool validText(const String& s){if(s.length()<1||s.length()>48)return false;for(char c:s)if(static_cast<unsigned char>(c)<32)return false;return true;}
bool readLoanMinutes(JsonObjectConst person, int& minutes) {
  const JsonVariantConst value = person["loanMinutes"];
  if (!value.isNull()) {
    if (!value.is<int>()) return false;
    minutes = value.as<int>();
    return validLoanMinutes(minutes);
  }
  const JsonVariantConst legacy = person["loanHours"];
  if (legacy.isNull()) { minutes = DEFAULT_LOAN_MINUTES; return true; }
  if (!legacy.is<int>() || legacy.as<int>() < 1 || legacy.as<int>() > MAX_LOAN_MINUTES / 60) return false;
  minutes = legacy.as<int>() * 60;
  return true;
}
void encode(JsonDocument& d, bool internal = false){
 d["version"]=1; JsonArray ps=d["people"].to<JsonArray>();
 for(const auto& p:model.people){JsonObject o=ps.add<JsonObject>();o["uid"]=p.uid;o["name"]=p.name;o["quota"]=p.quota;o["loanMinutes"]=p.loanMinutes;if(internal && !p.issue.empty())o["issue"]=p.issue;}
 JsonArray is=d["items"].to<JsonArray>();
 for(const auto& i:model.items){JsonObject o=is.add<JsonObject>();o["uid"]=i.uid;o["name"]=i.name;o["category"]=i.category;o["borrower"]=i.borrower;o["due"]=i.due;if(internal && !i.due && i.pendingMinutes)o["pendingMinutes"]=i.pendingMinutes;}
 JsonArray es=d["events"].to<JsonArray>();for(const auto& e:events){JsonObject o=es.add<JsonObject>();o["action"]=e.action;o["user"]=e.user;o["item"]=e.item;o["at"]=e.at;o["uptime"]=e.uptime;
  if(!e.id.empty()){o["eventId"]=e.id;o["userUid"]=e.userUid;if(internal && !e.issue.empty())o["issue"]=e.issue;}
 }
}
constexpr char STATE_PATH[] = "/lending-v2.json";
constexpr char NEXT_STATE_PATH[] = "/lending-v2.tmp";
constexpr size_t MAX_STATE_BYTES = 32768;
bool save(){
 if(!storageOk)return false;
 JsonDocument d;encode(d,true);
 const size_t size = measureJson(d);
 if(d.overflowed() || size > MAX_STATE_BYTES)return false;
 File next = LittleFS.open(NEXT_STATE_PATH, "w");
 if(!next)return false;
 const size_t written = serializeJson(d,next);
 next.close();
 if(written != size)return false;
 next = LittleFS.open(NEXT_STATE_PATH, "r");
 const bool complete = next && next.size() == size;
 next.close();
 if(!complete || !LittleFS.rename(NEXT_STATE_PATH, STATE_PATH))return false;
 cloudDirty=true;
 inventoryCacheDirty=true;
 return true;
}
void updateCloud(){
 if(!cloudEnabled || !storageOk || wifiPhase!=WiFiPhase::Connected || !epochNow())return;
 const uint32_t now=millis();
 const uint32_t elapsed=now-cloudQueuedAt;
 if(elapsed<CLOUD_QUEUE_RETRY_MS || (!cloudDirty && elapsed<CLOUD_REFRESH_MS))return;
 cloudQueuedAt=now;
 JsonDocument d;encode(d,true);d["activityVersion"]=1;d["issuanceVersion"]=1;String payload;
 if(!d.overflowed() && serializeJson(d,payload)==measureJson(d) && CloudSync::enqueue(std::move(payload)))cloudDirty=false;
}
bool load(){
 const bool current = LittleFS.exists(STATE_PATH);
 if(!current && !prefs.isKey("state"))return true;
 JsonDocument d;
 if (current) {
  File state = LittleFS.open(STATE_PATH, "r");
  if(!state || state.size()>MAX_STATE_BYTES || deserializeJson(d,state))return false;
 } else if(deserializeJson(d,prefs.getString("state","")))return false;
 if(d["version"].as<int>()!=1||!d["people"].is<JsonArray>()||!d["items"].is<JsonArray>()||!d["events"].is<JsonArray>())return false;
 Model next;
 for(JsonObject o:d["people"].as<JsonArray>()){
  String uid=o["uid"].as<String>(), name=o["name"].as<String>();int quota=o["quota"]|0;
  int minutes;
  if(!validUid(uid)||!validText(name)||!readLoanMinutes(o,minutes)||!next.addPerson({uid.c_str(),name.c_str(),quota,minutes,o["issue"] | ""}))return false;
 }
 for(JsonObject o:d["items"].as<JsonArray>()){
  String uid=o["uid"].as<String>(),name=o["name"].as<String>(),cat=o["category"].as<String>(),owner=o["borrower"].as<String>();int64_t due=o["due"].as<int64_t>();
  if(!validUid(uid)||!validText(name)||!validText(cat)||(!owner.isEmpty()&&next.person(owner.c_str())<0)||due<0||!next.addItem({uid.c_str(),name.c_str(),cat.c_str(),owner.c_str(),due}))return false;
  const int ownerIndex=next.person(owner.c_str());
  const int legacyPending = o["pendingHours"] | 0;
  if (legacyPending < 0 || legacyPending > MAX_LOAN_MINUTES / 60) return false;
  const int fallback = !due && ownerIndex >= 0 ? next.people[ownerIndex].loanMinutes : 0;
  const int pending = o["pendingMinutes"] | (legacyPending ? legacyPending * 60 : fallback);
  if(pending && (!validLoanMinutes(pending) || owner.isEmpty() || due))return false;
  next.items.back().pendingMinutes=pending;
 }
 if(d["events"].size()>20)return false;
 for(JsonObject o:d["events"].as<JsonArray>())events.push_back({o["action"].as<std::string>(),o["user"].as<std::string>(),o["item"].as<std::string>(),o["at"].as<int64_t>(),o["uptime"].as<uint32_t>(),o["eventId"] | "",o["userUid"] | "",o["issue"] | ""});
 model=std::move(next);
 return current || save();
}
void setLockOutput(bool on) {
  if (lockTimer) digitalWrite(RELAY_PIN, on != relayActiveLow ? HIGH : LOW);
  relayOn = on;
}
void startSuccessFlash() {
  successFlashAt = millis();
  successFlashActive = true;
  errorFlashActive = false;
}
void updateStatusLeds() {
  const uint32_t red = Adafruit_NeoPixel::Color(255, 0, 0);
  const uint32_t green = Adafruit_NeoPixel::Color(0, 255, 0);
  const uint32_t white = Adafruit_NeoPixel::Color(85, 85, 85);
  const uint32_t yellow = Adafruit_NeoPixel::Color(128, 127, 0);
  constexpr uint32_t off = 0;
  static uint32_t displayedColor = off;

  const uint32_t now = millis();
  const bool waitingForUser = readerOk && storageOk && activeUid.isEmpty();
  uint32_t color = activeUid.isEmpty() ? off : white;

  const uint32_t successElapsed = now - successFlashAt;
  if (successFlashActive && successElapsed >= 6 * 180) successFlashActive = false;
  if (successFlashActive) color = (successElapsed / 180) % 2 == 0 ? green : off;

  const uint32_t errorElapsed = now - errorFlashAt;
  if (errorFlashActive && errorElapsed >= 2 * RED_ERROR_FLASH_MS * RED_ERROR_FLASH_COUNT) {
    errorFlashActive = false;
  }
  if (errorFlashActive) {
    const bool firstHalf = (errorElapsed / RED_ERROR_FLASH_MS) % 2 == 0;
    color = timeoutFlash ? (firstHalf ? yellow : off) : (waitingForUser != firstHalf ? red : off);
  }

  constexpr uint32_t waitingPauseMs = 500;
  constexpr uint32_t breathHalfCycleMs = 1200;
  constexpr uint32_t rainbowCycleMs = 7200;
  constexpr uint32_t frameIntervalMs = 32;
  static bool waitingLightActive = false;
  static uint32_t waitingLightAt = 0;
  if (waitingForUser && !errorFlashActive && !successFlashActive) {
    if (!waitingLightActive) {
      waitingLightActive = true;
      waitingLightAt = now;
    }
    const uint32_t waitingElapsed = now - waitingLightAt;
    if (waitingElapsed >= waitingPauseMs) {
      const uint32_t animationMs = waitingElapsed - waitingPauseMs;
      const uint32_t frameMs = animationMs - animationMs % frameIntervalMs;
      const uint32_t phase = frameMs % (2 * breathHalfCycleMs);
      const uint32_t ramp = phase <= breathHalfCycleMs ? phase : 2 * breathHalfCycleMs - phase;
      const uint8_t intensity = static_cast<uint8_t>(255 * ramp / breathHalfCycleMs);
      const uint16_t hue = static_cast<uint16_t>((frameMs % rainbowCycleMs) * 65536UL / rainbowCycleMs);
      const uint32_t rainbow = Adafruit_NeoPixel::ColorHSV(hue);
      const uint32_t r = (rainbow >> 16) & 0xff;
      const uint32_t g = (rainbow >> 8) & 0xff;
      const uint32_t b = rainbow & 0xff;
      // Keep mixed colors within the same total brightness as the old red glow.
      const uint32_t total = r + g + b;
      color = Adafruit_NeoPixel::Color(r * intensity / total, g * intensity / total, b * intensity / total);
    }
  } else {
    waitingLightActive = false;
  }

  if (door.isAuthorizedOpen() && doorRemainingMs() <= DOOR_WARNING_MS) {
    color = (door.openElapsed(now) / 250) % 2 == 0 ? yellow : off;
  }
  if (door.isAlarmActive()) color = (door.alarmElapsed(now) / 250) % 2 == 0 ? red : off;

  if (color != displayedColor) {
    statusStrip.fill(color);
    statusStrip.show();
    displayedColor = color;
  }
}
void buzzerOff(){digitalWrite(BUZZER_PIN,(!BUZZER_PASSIVE && BUZZER_ACTIVE_LOW)?HIGH:LOW);}
void buzzerTimeout(void*){buzzerOff();}
void beepOnce(){
 if(!BUZZER_ENABLED)return;
 if(BUZZER_PASSIVE){tone(BUZZER_PIN,BUZZER_HZ,BUZZER_MS);return;}
 if(!buzzerTimer)return;
 esp_timer_stop(buzzerTimer); // already stopped is harmless
 digitalWrite(BUZZER_PIN,BUZZER_ACTIVE_LOW?LOW:HIGH);
 if(esp_timer_start_once(buzzerTimer,uint64_t(BUZZER_MS)*1000)!=ESP_OK)buzzerOff();
}
void stopBuzzer() {
  if (!BUZZER_ENABLED) return;
  if (BUZZER_PASSIVE) noTone(BUZZER_PIN);
  else if (buzzerTimer) esp_timer_stop(buzzerTimer);
  buzzerOff();
}
void beepForCard() {
  beepOnce();
  if (BUZZER_ENABLED) Serial.println("RFID_BEEP");
}
// The timer callback runs independently of the web/reader loop.
void lockTimeout(void*) {
  relayReleased.store(true);
  setLockOutput(false);
}
void relockDoor() {
  door.revokeOpening();
  // If expiry already queued the callback, let it finish before another unlock.
  if (relayOn.load() && lockTimer && esp_timer_stop(lockTimer) == ESP_OK) lockTimeout(nullptr);
}
void scheduleReaderRecovery(bool afterRelease) {
  readerRecoveryPending = true;
  recoveringAfterRelease = afterRelease;
  readerRecoveryAt = millis();
}
bool unlockDoor(){
 if(!relayConfigured)return true; // allow bench demonstration without a lock
 if(!lockTimer)return false;
 if(relayOn.load())return true; // never extend an existing unlock window
 setLockOutput(true);
 if(esp_timer_start_once(lockTimer,uint64_t(RELAY_MS)*1000)!=ESP_OK){setLockOutput(false);return false;}
 scheduleReaderRecovery(false);
 return true;
}
void cancel(const String& msg){activeUid="";waitingForDoor=false;relockDoor();announce(msg);}
bool readDoorOpen() {
  return digitalRead(DOOR_SENSOR_PIN) == (DOOR_CLOSED_LOW ? HIGH : LOW);
}
void updateDoor() {
  if (!DOOR_SENSOR_ENABLED) return;
  const uint32_t now = millis();
  const bool wasAlarm = door.isAlarmActive();
  const bool wasOpen = door.isOpen();
  door.update(readDoorOpen(), now, DOOR_DEBOUNCE_MS, RELAY_MS, DOOR_ALARM_MS,
              DOOR_OPEN_MS, DOOR_ALARM_DELAY_MS);
  if (door.isOpen() != wasOpen) Serial.println(door.isOpen() ? "DOOR_OPEN" : "DOOR_CLOSED");
  if (door.isAuthorizedOpen()) waitingForDoor = false;
  if (wasOpen && !door.isOpen()) cancel("DOOR_LOCKED");
  if (!wasAlarm && door.isAlarmActive()) {
    captureArmed = false;
    errorFlashActive = false;
    successFlashActive = false;
    cancel(door.activeAlarm() == DoorMonitor::Alarm::HeldOpen ? "DOOR_HELD_ALARM" : "DOOR_ALARM");
  } else if (wasAlarm && !door.isAlarmActive()) {
    stopBuzzer();
    announce(door.needsClosing() ? "DOOR_CLOSE_REQUIRED" : "DOOR_LOCKED");
  }
  static uint32_t lastAlarmBeepAt = 0;
  static bool wasWarning = false;
  const bool warning = door.isAuthorizedOpen() && doorRemainingMs() <= DOOR_WARNING_MS;
  if (warning && !wasWarning) {
    Serial.println("DOOR_CLOSE_WARNING");
    beepOnce();
  }
  wasWarning = warning;
  if (door.isAlarmActive() && (!wasAlarm || now - lastAlarmBeepAt >= 320)) {
    beepOnce();
    lastAlarmBeepAt = now;
  }
}
bool doorBlocksOperation() { return door.isAlarmActive() || door.needsClosing(); }
bool doorBusy() { return doorBlocksOperation() || door.isOpen(); }
uint32_t doorRemainingMs() {
  if (!door.isAuthorizedOpen()) return 0;
  const uint32_t elapsed = door.openElapsed(millis());
  return elapsed < DOOR_OPEN_MS ? DOOR_OPEN_MS - elapsed : 0;
}
const char* doorStatus() {
  if (door.activeAlarm() == DoorMonitor::Alarm::HeldOpen) return "DOOR_HELD_ALARM";
  if (door.activeAlarm() == DoorMonitor::Alarm::Forced) return "DOOR_ALARM";
  if (door.needsClosing()) return "DOOR_CLOSE_REQUIRED";
  if (door.isAuthorizedOpen() && doorRemainingMs() <= DOOR_WARNING_MS && !errorFlashActive)
    return "DOOR_CLOSE_WARNING";
  return "";
}
const char* displayedStatus() {
  const char* currentDoorStatus = doorStatus();
  if (*currentDoorStatus) return currentDoorStatus;
  if (status == "DOOR_NOT_OPENED") return "CANCELLED";
  return status.c_str();
}
uint32_t sessionRemainingMs() {
  if (activeUid.isEmpty()) return 0;
  if (door.isAuthorizedOpen()) return doorRemainingMs();
  const uint32_t limit = waitingForDoor ? RELAY_MS : DOOR_OPEN_MS;
  const uint32_t elapsed = millis() - userScanAt;
  return elapsed < limit ? limit - elapsed : 0;
}
void expireSession() {
  if (waitingForDoor && !relayOn.load() && !door.hasOpeningPermit()) {
    cancel("DOOR_NOT_OPENED");
 } else if (!waitingForDoor && !activeUid.isEmpty() && sessionRemainingMs() == 0) {
    cancel("TIMEOUT");
  }
}
void resetIdleMessage() {
  if (status != "READY" && readerOk && storageOk && activeUid.isEmpty() &&
      !captureArmed && !relayOn.load() && !doorBusy() && millis() - statusChangedAt >= IDLE_MESSAGE_MS) {
    announce("READY");
  }
}
void updateCloudOperation() {
  if (!cloudEnabled) return;
  static CloudSync::OperationState state{};
  CloudSync::ModeCommand deletion{};
  if(storageOk && activeUid.isEmpty() && !doorBusy() && !relayOn.load() && CloudSync::takeCardDeletion(deletion)) {
    for(auto person=model.people.begin();person!=model.people.end();++person) {
      if(!CloudSync::matchesSubject(deletion,person->uid,person->issue) || model.borrowed(person->uid)>0)continue;
      const auto index=person-model.people.begin();
      Person copy=std::move(*person);
      model.people.erase(person);
      if(!save()) model.people.insert(model.people.begin()+index,std::move(copy));
      break;
    }
  }
  CloudSync::ModeCommand command{};
  bool changed = false;
  if (CloudSync::takeModeCommand(command) && command.id[0] && epochNow() > 0 && epochNow() < command.expires &&
      strcmp(command.id, state.ack) != 0) {
    if (command.cancelSession[0]) {
      state.applied = !activeUid.isEmpty() && strcmp(command.cancelSession, sessionId) == 0 &&
                      sessionSubject[0] && strcmp(command.subject, sessionSubject) == 0;
      if (state.applied) cancel("CANCELLED");
    } else {
      state.applied = readerOk && storageOk && !doorBusy() && activeUid.isEmpty() && !relayOn.load() &&
                      !captureArmed && !CloudSync::pairingActive();
      if (state.applied && returning != command.returning) {
        returning = command.returning;
        cancel("MODE_CHANGED");
      }
    }
    memcpy(state.ack, command.id, sizeof(state.ack));
    changed = true;
  }
  const bool active = !activeUid.isEmpty();
  const char* currentDoorStatus = doorStatus();
  const char* current = *currentDoorStatus ? currentDoorStatus : !storageOk ? "STORAGE_ERROR" :
                        !readerOk ? "READER_UNAVAILABLE" : status.c_str();
  const bool opening = door.isAuthorizedOpen();
  const bool doorOpen = door.isOpen();
  const uint32_t openedAt = opening ? door.openingTime() : 0;
  const bool canRegister = readerOk && storageOk && !doorBusy() && !active && !relayOn.load() && !captureArmed;
  if (changed || strcmp(state.status, current) != 0 || state.returning != returning ||
      state.sessionActive != active || (active && state.sessionStartedAt != userScanAt) ||
      state.doorCounting != opening || state.doorOpenedAt != openedAt || state.canRegister != canRegister ||
      state.doorOpen != doorOpen || state.waitingForDoor != waitingForDoor) {
    strlcpy(state.status, current, sizeof(state.status));
    state.returning = returning;
    state.sessionActive = active;
    state.sessionStartedAt = userScanAt;
    state.doorCounting = opening;
    state.doorOpenedAt = openedAt;
    state.doorOpen = doorOpen;
    state.waitingForDoor = waitingForDoor;
    strlcpy(state.sessionId, active ? sessionId : "", sizeof(state.sessionId));
    strlcpy(state.sessionSubject, active ? sessionSubject : "", sizeof(state.sessionSubject));
    state.canRegister = canRegister;
    ++state.revision;
    CloudSync::reportOperation(state);
  }
}
void registerCloudCard(const CloudSync::Pairing& pairing, const String& uid) {
  if (!CloudSync::canSubmitCard(pairing)) return;
  const char* error = nullptr;
  const char* name = pairing.registrationName;
  if (model.item(uid.c_str()) >= 0) error = "item_card";
  else if (model.person(uid.c_str()) >= 0) error = "already_registered";
  else if (!validUid(uid) || !validText(name)) error = "save_failed";
  else if (!model.addPerson({uid.c_str(), name, 3, DEFAULT_LOAN_MINUTES, newEventId()})) error = "capacity";
  else if (!save()) {
    model.people.pop_back();
    error = "save_failed";
  }
  const char* issue = error ? "" : model.people.back().issue.c_str();
  if (CloudSync::submitCard(pairing, uid, name, issue, error) && !error) {
    startSuccessFlash();
    announce("PAIRING_CARD_SENT");
  }
}
void scan(const String& uid){
 updateDoor();
 if (door.isAlarmActive()) {
  if (door.activeAlarm() == DoorMonitor::Alarm::Forced && storageOk && model.person(uid.c_str()) >= 0) {
   door.silenceForcedAlarm();
   stopBuzzer();
   cancel(door.needsClosing() ? "DOOR_CLOSE_REQUIRED" : "DOOR_ALARM_CLEARED");
  }
  return;
 }
 if (door.needsClosing()) return;
 if (captureArmed) {
  const bool stillWaiting = captureRemainingMs() > 0;
  captureArmed = false;
  if (!stillWaiting) return;
  capturedUid = uid;
  lastUid = uid;
  beepForCard();
  Serial.println("UID: " + uid + " (registration)");
  return;
 }
 expireSession();
 lastUid=uid;Serial.println("UID: "+uid);
 if(!storageOk){beepForCard();announce("STORAGE_ERROR");return;}
 int p=model.person(uid.c_str());
 CloudSync::Pairing pairing{};
 if(activeUid.isEmpty() && !doorBusy() && !relayOn.load() && CloudSync::readPairing(pairing)){
  if(pairing.registrationName[0]){beepForCard();registerCloudCard(pairing,uid);return;}
  if(p<0){beepForCard();announce("PAIRING_NEEDS_USER_CARD");return;}
  if(CloudSync::submitCard(pairing,uid,model.people[p].name.c_str(),model.people[p].issue.c_str())){
   beepForCard();
   startSuccessFlash();
   announce("PAIRING_CARD_SENT");
  }
  return;
 }
 if(p>=0){
  if(door.isOpen() || relayOn.load())return;
  if(userBeepRecorded && uid == lastUserBeepUid && millis() - lastUserBeepAt < USER_CARD_FEEDBACK_MS)return;
  lastUserBeepAt = millis();
  lastUserBeepUid = uid;
  userBeepRecorded = true;
  beepForCard();
  const uint32_t unlockAt = millis();
  if(!unlockDoor()){cancel("LOCK_ERROR");return;}
  waitingForDoor = DOOR_SENSOR_ENABLED && relayOn.load();
  if(waitingForDoor)door.permitOpening(unlockAt);
  activeUid=uid;
  userScanAt=millis();
  if (cloudEnabled) {
    strlcpy(sessionId, newEventId().c_str(), sizeof(sessionId));
    CloudSync::operationSubject(model.people[p].uid, model.people[p].issue, sessionSubject);
  }
  startSuccessFlash();
  announce("IDENTIFIED");
  return;
 }
 const int item = model.item(uid.c_str());
 if(item<0){
  if(userBeepRecorded && millis() - lastUserBeepAt < USER_CARD_FEEDBACK_MS)return;
  beepForCard();
  announce("UNKNOWN_CARD");
  return;
 }
 if(waitingForDoor)return;
 beepForCard();
 if(activeUid.isEmpty()){announce("NO_USER");return;}
  const size_t itemIndex = item;
  const Item previous = model.items[itemIndex];
  std::string result=model.transact(activeUid.c_str(),uid.c_str(),returning,epochNow());
 if(result=="BORROWED"||result=="RETURNED"){
  int pi=model.person(activeUid.c_str()),ii=model.item(uid.c_str());
   Event oldest{};
   const bool full = events.size() >= 20;
   if(full){oldest=std::move(events.front());events.erase(events.begin());}
   events.push_back({result,model.people[pi].name,model.items[ii].name,epochNow(),millis()/1000,newEventId(),activeUid.c_str(),model.people[pi].issue});
   if(!save()){
     model.items[itemIndex]=previous;
     events.pop_back();
     if(full)events.insert(events.begin(),std::move(oldest));
     announce("SAVE_FAILED");return;
   }
  startSuccessFlash();
 }
 announce(result.c_str());
}
void initializeReader() {
  reader.PCD_Init();
  delay(50);
  const byte version = reader.PCD_ReadRegister(MFRC522::VersionReg);
  readerOk = version != 0 && version != 0xFF;
  Serial.printf("RC522 version: 0x%02X (%s)\n", version, readerOk ? "detected" : "NOT detected");
}
void resetReader() {
  pinMode(RFID_RST, OUTPUT);
  digitalWrite(RFID_RST, LOW);
  delay(2);
  digitalWrite(RFID_RST, HIGH);
  delay(50);
  initializeReader();
  Serial.println(readerOk ? "RFID_RESET_OK" : "RFID_RESET_FAILED");
}
bool recoverReaderAfterRelaySwitch() {
  if (relayReleased.exchange(false)) scheduleReaderRecovery(true);
  if (!readerRecoveryPending) return false;
  if (uint32_t(millis() - readerRecoveryAt) >= READER_SETTLE_MS) {
    readerRecoveryPending = false;
    Serial.println(recoveringAfterRelease ? "RFID_AUTO_RESET: relay released"
                                         : "RFID_AUTO_RESET: relay energized");
    resetReader();
    missingCardProbes = 0;
    return relayReleased.load();
  }
  return true;
}
void readPresentedCard() {
  if (!readerOk) return;
  if (lastScanUid.isEmpty()) {
    if (!reader.PICC_IsNewCardPresent()) return;
  } else {
    const uint32_t now = millis();
    if (now - cardProbeAt < 80) return;
    cardProbeAt = now;
    byte atqa[2];
    byte size = sizeof(atqa);
    // REQA ignores a halted card. WUPA checks whether it is still on the reader.
    const auto presence = reader.PICC_WakeupA(atqa, &size);
    if (presence == MFRC522::STATUS_TIMEOUT) {
      if (++missingCardProbes >= 2) lastScanUid.clear();
      return;
    }
    missingCardProbes = 0;
    if (presence != MFRC522::STATUS_OK && presence != MFRC522::STATUS_COLLISION) return;
  }
  if (!reader.PICC_ReadCardSerial()) return;
  String uid;
  for (byte i = 0; i < reader.uid.size; ++i) {
    if (reader.uid.uidByte[i] < 16) uid += '0';
    uid += String(reader.uid.uidByte[i], HEX);
  }
  uid.toUpperCase();
  reader.PICC_HaltA();
  reader.PCD_StopCrypto1();
  if (uid == lastScanUid) return;
  lastScanUid = uid;
  missingCardProbes = 0;
  scan(uid);
}
void startSetupAp() {
  if (setupApOn) return;
  apRetryAt = millis();
  if (!WiFi.softAP(AP_SSID, AP_PASSWORD)) {
    Serial.println("ERROR: AP start failed");
    return;
  }
  if (!WiFi.softAPConfig(setupIp, setupIp, IPAddress(255, 255, 255, 0))) {
    WiFi.softAPdisconnect(true);
    Serial.println("ERROR: AP address setup failed");
    return;
  }
  setupApOn = true;
  webNeedsStart.store(true);
  Serial.println("WIFI_SETUP: http://" + setupIp.toString());
}
void queueWiFiJoin(const WiFiCredentials& network, bool saveOnSuccess) {
  trialNetwork = network;
  saveTrialNetwork = saveOnSuccess;
  wifiPhase = WiFiPhase::Queued;
  wifiMessage = "正在嘗試連線，請稍候。";
}
void updateWiFi() {
  const uint32_t now = millis();
  if (setupApOn && !WiFi.AP.started()) setupApOn = false;
  if (!setupApOn && now - apRetryAt >= 5000) startSetupAp();
  if (wifiPhase == WiFiPhase::Queued) {
    WiFi.scanDelete();
    WiFi.setMinSecurity(trialNetwork.password[0] ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN);
    WiFi.begin(trialNetwork.ssid, trialNetwork.password);
    wifiPhaseAt = millis();
    wifiPhase = WiFiPhase::Joining;
    return;
  }
  if (wifiPhase == WiFiPhase::Joining) {
    if (WiFi.status() == WL_CONNECTED && WiFi.localIP() != IPAddress(0, 0, 0, 0) &&
        WiFi.SSID() == trialNetwork.ssid) {
      if (WiFi.localIP() == setupIp) {
        WiFi.disconnect(false, false);
        trialNetwork = {};
        wifiPhase = WiFiPhase::Setup;
        wifiPhaseAt = now;
        wifiMessage = "路由器分配的 IP 與設定頁相同，請選其他 Wi-Fi。";
        startSetupAp();
        return;
      }
      const bool saved = !saveTrialNetwork ||
          networkPrefs.putBytes("wifi", &trialNetwork, sizeof(trialNetwork)) == sizeof(trialNetwork);
      if (saved) {
        savedNetwork = trialNetwork;
        trialNetwork = {};
        wifiPhase = WiFiPhase::Connected;
        wifiPhaseAt = now;
        wifiMessage = "Wi-Fi 已連線。箱上操作面板可繼續使用本機熱點。";
        sntp_set_time_sync_notification_cb([](timeval*) { ntpReady.store(true); });
        configTime(0, 0, "time.google.com", "pool.ntp.org");
        cloudDirty = true;
        Serial.println("WIFI_CONNECTED: " + WiFi.localIP().toString());
        return;
      }
      wifiMessage = "已連上 Wi-Fi，但無法儲存設定。請再試一次。";
    } else {
      if (now - wifiPhaseAt < WIFI_CONNECT_MS) return;
      wifiMessage = "Wi-Fi 連線失敗。請確認網路名稱、密碼和 2.4 GHz 訊號後再試。";
    }
    WiFi.disconnect(false, false);
    trialNetwork = {};
    wifiPhase = WiFiPhase::Setup;
    wifiPhaseAt = now;
    startSetupAp();
    return;
  }
  if (wifiPhase == WiFiPhase::Connected) {
    if (WiFi.status() != WL_CONNECTED) {
      queueWiFiJoin(savedNetwork, false);
    }
    return;
  }
  if (savedNetwork.ssid[0] && now - wifiPhaseAt >= WIFI_RETRY_MS &&
      WiFi.scanComplete() != WIFI_SCAN_RUNNING) {
    queueWiFiJoin(savedNetwork, false);
  }
}
void serialCommand(const String& input){
 JsonDocument d;if(deserializeJson(d,input)){Serial.println("ERROR: JSON required; see README");return;}
 String cmd=d["cmd"].as<String>();
 if(cmd=="wifi_setup"){
   startSetupAp();
   wifiMessage = "可以選擇要切換的 Wi-Fi。";
   return;
 }
 if(cmd=="rfid_reset"){resetReader();missingCardProbes=0;return;}
 if(cmd=="status"){JsonDocument out;encode(out);serializeJson(out,Serial);Serial.println();return;}
 if(cmd=="mode"){String v=d["value"].as<String>();if(v!="borrow"&&v!="return"){Serial.println("ERROR: invalid mode");return;}if(doorBusy()){Serial.println("DOOR_BUSY");return;}const bool nextReturning=v=="return";if(nextReturning!=returning){returning=nextReturning;cancel("MODE_CHANGED");}return;}
 if(cmd=="cancel"){cancel("CANCELLED");return;}
 if (cmd == "relay_config") {
   String trigger = d["trigger"].as<String>();
   if (trigger != "low" && trigger != "high" && trigger != "off") {
     Serial.println("ERROR: trigger must be low, high or off");
   } else if (!storageOk || prefs.putString("relay_trigger", trigger) != trigger.length()) {
     Serial.println("ERROR: relay setting could not be saved");
   } else {
     Serial.println("RELAY_SAVED: press EN/RESET to apply");
   }
   return;
 }
 if(cmd!="user"&&cmd!="item"&&cmd!="delete"){Serial.println("ERROR: unknown command");return;}
 if(!storageOk){announce("STORAGE_ERROR");return;}
 String uid=d["uid"].as<String>();uid.toUpperCase();
 if(!validUid(uid)){Serial.println("ERROR: UID must be 8/14/20 hex characters");return;}
 if (cmd == "delete") {
   Model before = model;
   if (const char* error = model.removeCard(uid.c_str())) {
     Serial.print("ERROR: ");
     Serial.println(error);
     return;
   }
   if (!save()) {
     model = before;
     announce("SAVE_FAILED");
     return;
   }
   cancel("DELETED");
   return;
 }
 String name=d["name"].as<String>();
 if(!validText(name)){Serial.println("ERROR: name must be 1..48 UTF-8 bytes");return;}
 Model before=model;bool ok=false;
 if(cmd=="user"){
  int minutes;
  if(!readLoanMinutes(d.as<JsonObjectConst>(),minutes)){Serial.println("ERROR: loanMinutes must be an integer from 1 to 525600");return;}
  ok=model.addPerson({uid.c_str(),name.c_str(),d["quota"]|3,minutes,newEventId()});
 }
 else {String cat=d["category"].as<String>();if(validText(cat))ok=model.addItem({uid.c_str(),name.c_str(),cat.c_str(),"",0});}
 if(!ok){Serial.println("ERROR: duplicate UID, invalid quota/category or capacity reached");return;}
 if(!save()){model=before;announce("SAVE_FAILED");return;}
 cancel("REGISTERED");
}
// Browser CORS is scoped to our dashboard origin. Local access still works offline.
bool allowBrowserOrigin(){
 String origin=server.header("Origin");
 String localOrigin=String("http://")+WiFi.softAPIP().toString();
 if(!origin.isEmpty() && origin!=DASHBOARD_ORIGIN && origin!=localOrigin){server.send(403,"text/plain","Origin not allowed");return false;}
 if(origin==DASHBOARD_ORIGIN){
  server.sendHeader("Access-Control-Allow-Origin",DASHBOARD_ORIGIN);
  server.sendHeader("Vary","Origin");
  server.sendHeader("Access-Control-Allow-Methods","GET, POST, OPTIONS");
  server.sendHeader("Access-Control-Allow-Headers","Content-Type, X-Requested-With");
  server.sendHeader("Access-Control-Allow-Private-Network","true");
 }
 return true;
}
bool localPost(){if(!allowBrowserOrigin())return false;if(server.header("X-Requested-With")!="RFID"){server.send(403,"text/plain","Missing RFID header");return false;}return true;}
void sendCardEditResult(int code, const char* message) {
  server.send(code, "text/plain; charset=utf-8", message);
}
bool authorizeAdminWrite() {
  const String localOrigin = String("http://") + WiFi.softAPIP().toString();
  if (server.hostHeader() != WiFi.softAPIP().toString() ||
      server.header("Origin") != localOrigin || server.header("X-Requested-With") != "RFID") {
    sendCardEditResult(403, "請在 ESP32 本機網頁操作。");
    return false;
  }
  if (!storageOk) {
    sendCardEditResult(503, "儲存空間異常，無法修改。");
    return false;
  }
  return true;
}
bool authorizeWiFiSetup(bool write) {
  const String host = setupIp.toString();
  const String origin = server.header("Origin");
  if (!setupApOn || server.hostHeader() != host ||
      (write ? origin != "http://" + host || server.header("X-Requested-With") != "RFID"
             : !origin.isEmpty() && origin != "http://" + host)) {
    sendCardEditResult(403, "請連上借還箱的設定熱點後操作。");
    return false;
  }
  return true;
}
bool wifiJoining() {
  return wifiPhase == WiFiPhase::Queued || wifiPhase == WiFiPhase::Joining;
}
void sendWiFiStatus() {
  if (!authorizeWiFiSetup(false)) return;
  JsonDocument d;
  d["message"] = wifiMessage;
  d["connecting"] = wifiJoining();
  d["connected"] = wifiPhase == WiFiPhase::Connected;
  d["ssid"] = wifiJoining() ? trialNetwork.ssid : savedNetwork.ssid;
  const int16_t scan = WiFi.scanComplete();
  d["scanning"] = scan == WIFI_SCAN_RUNNING;
  d["scanReady"] = scan >= 0;
  JsonArray networks = d["networks"].to<JsonArray>();
  if (!wifiJoining() && scan > 0) {
    for (int16_t i = 0; i < scan && networks.size() < 24; ++i) {
      const String ssid = WiFi.SSID(i);
      if (ssid.isEmpty()) continue;
      bool duplicate = false;
      for (JsonVariant entry : networks) if (entry.as<String>() == ssid) duplicate = true;
      if (!duplicate) networks.add(ssid);
    }
  }
  String json;
  serializeJson(d, json);
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json; charset=utf-8", json);
}
void handleWiFiScan() {
  if (!authorizeWiFiSetup(true)) return;
  if (wifiJoining()) { sendCardEditResult(409, "請等這次 Wi-Fi 連線完成。"); return; }
  if (WiFi.scanNetworks(true) == WIFI_SCAN_FAILED) {
    sendCardEditResult(503, "無法掃描 Wi-Fi，可以直接填寫網路名稱。");
    return;
  }
  sendCardEditResult(202, "正在掃描附近的 2.4 GHz Wi-Fi。");
}
void handleWiFiJoin() {
  if (!authorizeWiFiSetup(true)) return;
  if (!networkPrefsOk) { sendCardEditResult(503, "無法開啟 Wi-Fi 設定儲存空間。"); return; }
  if (wifiJoining() || WiFi.scanComplete() == WIFI_SCAN_RUNNING) {
    sendCardEditResult(409, "請等目前的掃描或連線完成。");
    return;
  }
  const String ssid = server.arg("ssid");
  const String password = server.arg("password");
  if (ssid.length() < 1 || ssid.length() > 32 ||
      (password.length() != 0 && (password.length() < 8 || password.length() > 63))) {
    sendCardEditResult(400, "網路名稱最多 32 個位元組，密碼需為 8～63 個字元。開放網路可留空。");
    return;
  }
  WiFiCredentials network{};
  ssid.toCharArray(network.ssid, sizeof(network.ssid));
  password.toCharArray(network.password, sizeof(network.password));
  queueWiFiJoin(network, true);
  sendCardEditResult(202, wifiMessage);
}
void handleCardCapture() {
  if (!authorizeAdminWrite()) return;
  const String action = server.arg("action");
  if (action == "cancel") {
    captureArmed = false;
    capturedUid = "";
    sendCardEditResult(200, "已取消讀取。");
    return;
  }
  if (action != "start") { sendCardEditResult(400, "未知操作。"); return; }
  expireSession();
  if (!activeUid.isEmpty() || relayOn.load() || doorBusy()) {
    sendCardEditResult(409, "請先結束借還，等解鎖輸出關閉後再讀取新卡。");
    return;
  }
  if (!readerOk) { sendCardEditResult(503, "未偵測到讀卡器。"); return; }
  capturedUid = "";
  captureStartedAt = millis();
  captureArmed = true;
  sendCardEditResult(200, "請在 20 秒內靠近要登錄的卡片。");
}
void savePixelCount() {
  if (!authorizeAdminWrite()) return;
  const String value = server.arg("count");
  bool digits = value.length() > 0 && value.length() <= 4;
  for (char c : value) digits = digits && isDigit(c);
  const long count = value.toInt();
  if (!digits || count < 1 || count > MAX_STATUS_PIXELS) {
    sendCardEditResult(400, "請輸入 1～1000 的整數。");
    return;
  }
  if (count != savedPixelCount) {
    const auto newCount = static_cast<uint16_t>(count);
    if (prefs.putUShort(STATUS_PIXEL_COUNT_KEY, newCount) != sizeof(newCount)) {
      sendCardEditResult(500, "燈條設定儲存失敗。");
      return;
    }
    savedPixelCount = newCount;
  }
  sendCardEditResult(200, "燈條顆數已儲存，請按 EN／RESET 使設定生效。");
}
bool readDecimal(const String& text, size_t maxDigits, int64_t& value) {
  if (text.isEmpty() || text.length() > maxDigits) return false;
  value = 0;
  for (char c : text) {
    if (c < '0' || c > '9') return false;
    value = value * 10 + (c - '0');
  }
  return true;
}
void manageRegisteredCard() {
  if (!authorizeAdminWrite()) return;
  String uid = server.arg("uid");
  uid.toUpperCase();
  if (!validUid(uid)) { sendCardEditResult(400, "請先選擇或刷讀 RFID 卡片。"); return; }
  const String action = server.arg("action");
  const int itemIndex = model.item(uid.c_str());
  const int personIndex = model.person(uid.c_str());
  if (action == "delete") {
    const Model before = model;
    if (const char* error = model.removeCard(uid.c_str())) {
      const String reason(error);
      if (reason == "ITEM_STILL_BORROWED") sendCardEditResult(409, "物品仍在借用中，請先歸還。");
      else if (reason == "USER_HAS_LOANS") sendCardEditResult(409, "這位使用者仍有未還物品。");
      else sendCardEditResult(404, "找不到這張卡，請重新整理。");
      return;
    }
    if (!save()) {
      model = before;
      sendCardEditResult(500, "儲存失敗，已恢復原資料。");
      return;
    }
    if (activeUid == uid) cancel("DELETED");
    if (capturedUid == uid) capturedUid = "";
    sendCardEditResult(200, "卡片已刪除。");
    return;
  }
  const bool adding = action == "add";
  if (!adding && action != "edit") { sendCardEditResult(400, "未知操作。"); return; }
  if (adding && (itemIndex >= 0 || personIndex >= 0)) {
    sendCardEditResult(409, "這張卡已登錄，請在清單中編輯。");
    return;
  }
  if (adding && uid != capturedUid) {
    sendCardEditResult(409, "請重新刷卡取得 UID。");
    return;
  }
  if (!adding && itemIndex < 0 && personIndex < 0) {
    sendCardEditResult(404, "找不到這張卡，請重新整理。");
    return;
  }
  String name = server.arg("name");
  name.trim();
  if (!validText(name)) {
    sendCardEditResult(400, "名稱需為 1～48 個 UTF-8 位元組（約 16 個中文字）。");
    return;
  }
  const String kind = server.arg("kind");
  if (adding && kind != "item" && kind != "user") {
    sendCardEditResult(400, "請選擇物品卡或使用者卡。");
    return;
  }
  const Model before = model;
  if (itemIndex >= 0 || (adding && kind == "item")) {
    String category = server.arg("category");
    category.trim();
    if (!validText(category)) {
      sendCardEditResult(400, "分類需為 1～48 個 UTF-8 位元組。");
      return;
    }
    if (adding) {
      if (!model.addItem({uid.c_str(), name.c_str(), category.c_str()})) {
        sendCardEditResult(409, "物品卡已達 50 張上限。");
        return;
      }
    } else {
      auto& item = model.items[itemIndex];
      if (server.hasArg("due")) {
        if (item.borrower.empty() || server.arg("borrower") != item.borrower.c_str() ||
            server.arg("previousDue") != String(static_cast<long long>(item.due))) {
          sendCardEditResult(409, "借用狀態已變更，請重新選擇物品後再修改。");
          return;
        }
        int64_t due;
        if (!readDecimal(server.arg("due"), 10, due) || due < 1704067200 || due > 4102444800LL) {
          sendCardEditResult(400, "請選擇有效的應還日期和時間。");
          return;
        }
        item.due = due;
        item.pendingMinutes = 0;
      }
      item.name = name.c_str();
      item.category = category.c_str();
    }
  } else {
    int64_t quota;
    if (!readDecimal(server.arg("quota"), 2, quota) || quota < 1 || quota > 20) {
      sendCardEditResult(400, "借用額度須為 1～20 的整數。");
      return;
    }
    int64_t loanMinutes = adding ? DEFAULT_LOAN_MINUTES : model.people[personIndex].loanMinutes;
    if (server.hasArg("loanMinutes") && (!readDecimal(server.arg("loanMinutes"), 6, loanMinutes) ||
        !validLoanMinutes(static_cast<int>(loanMinutes)))) {
      sendCardEditResult(400, "借用期限須為 1～525600 分鐘的整數。");
      return;
    }
    if (adding) {
      if (!model.addPerson({uid.c_str(), name.c_str(), static_cast<int>(quota), static_cast<int>(loanMinutes), newEventId()})) {
        sendCardEditResult(409, "使用者卡已達 20 張上限。");
        return;
      }
    } else {
      model.people[personIndex].name = name.c_str();
      model.people[personIndex].quota = quota;
      model.people[personIndex].loanMinutes = loanMinutes;
    }
  }
  if (!save()) {
    model = before;
    sendCardEditResult(500, "儲存失敗，已恢復原資料。");
    return;
  }
  if (adding) capturedUid = "";
  sendCardEditResult(200, adding ? "卡片已新增。" : "已儲存。");
}

void repairOfflineLoanDueDates() {
 if(!storageOk || !epochNow())return;
 static uint32_t lastAttempt=millis()-5000;
 if(millis()-lastAttempt<5000)return;
 lastAttempt=millis();
 std::vector<size_t> repaired;
 for(size_t i=0; i<model.items.size(); ++i) {
   Item& item=model.items[i];
   if(!item.borrower.empty() && !item.due && item.pendingMinutes>0) {
     item.due=epochNow()+int64_t(item.pendingMinutes)*60;
     repaired.push_back(i);
   }
 }
 if(repaired.empty())return;
 // The on-disk representation only needs either an absolute due date or a pending duration.
 if(save()) {
   for(size_t i:repaired)model.items[i].pendingMinutes=0;
 } else {
   for(size_t i:repaired)model.items[i].due=0;
 }
}
bool partitionIsBlank(const esp_partition_t* partition) {
 uint8_t readback[512];
 for(size_t offset=0; offset<partition->size; offset+=sizeof(readback)) {
   const size_t count=std::min(sizeof(readback),static_cast<size_t>(partition->size)-offset);
   if(esp_partition_read(partition,offset,readback,count)!=ESP_OK) return false;
   for(size_t i=0;i<count;++i) if(readback[i]!=0xFF) return false;
 }
 return true;
}
bool mountLendingStorage() {
 if (!LittleFS.begin(false, "/littlefs", 5, "spiffs")) {
   if (prefs.isKey("fs_started")) return false;
   const esp_partition_t* partition=esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "spiffs");
   if (!partition || !partitionIsBlank(partition) || !LittleFS.begin(true, "/littlefs", 5, "spiffs")) return false;
 }
 return prefs.isKey("fs_started") || prefs.putBool("fs_started", true) == 1;
}
void sendBoxState(bool summary) {
 if(!allowBrowserOrigin())return;
 JsonDocument d;
 if(summary) {
   JsonArray items=d["items"].to<JsonArray>();
   const int64_t now=epochNow();
   for(const auto& item:model.items) {
     auto row=items.add<JsonObject>();
     row["name"]=item.name;row["category"]=item.category;
     row["borrowed"]=!item.borrower.empty();
     row["overdue"]=!item.borrower.empty() && item.due && now>item.due;
   }
   d["version"]=1;d["summary"]=true;
 }
 d["dashboardCors"]=true;d["status"]=displayedStatus();
 d["returning"]=returning;
 d["readerOk"]=readerOk;d["clockOk"]=epochNow()>0;d["relayEnabled"]=lockTimer!=nullptr;d["unlockOutput"]=relayOn.load();
 if(DOOR_SENSOR_ENABLED)d["doorOpen"]=door.isOpen();
 d["doorRemainingMs"]=doorRemainingMs();d["sessionRemainingMs"]=sessionRemainingMs();
 if(!summary) {
   d["lastUid"]=lastUid;d["pixelCount"]=statusStrip.numPixels();d["savedPixelCount"]=savedPixelCount;
   d["captureRemainingMs"]=captureRemainingMs();d["capturedUid"]=capturedUid;
   const int person=model.person(activeUid.c_str());d["activeName"]=person>=0?model.people[person].name:"";
   if(inventoryCacheDirty){
     JsonDocument inventory;encode(inventory);
     String encoded;
     if(inventory.overflowed() || serializeJson(inventory,encoded)!=measureJson(inventory)){
       server.send(503,"text/plain","Inventory unavailable");return;
     }
     inventoryCache=std::move(encoded);inventoryCacheDirty=false;
   }
 }
 String out;
 if(d.overflowed() || serializeJson(d,out)!=measureJson(d)){server.send(503,"text/plain","State unavailable");return;}
 if(!summary){
   out.remove(0,1);
   String response;
   if(!response.reserve(inventoryCache.length()+out.length())){server.send(503,"text/plain","Inventory unavailable");return;}
   response=inventoryCache;
   response.setCharAt(response.length()-1,',');
   response+=out;
   out=std::move(response);
 }
 server.sendHeader("Cache-Control","no-store");
 server.send(200,"application/json; charset=utf-8",out);
}
void runWeb(void*) {
 for(;;){
   if(webNeedsStart.exchange(false))server.begin();
   server.handleClient();
   vTaskDelay(pdMS_TO_TICKS(5)+1);
 }
}
void setup(){
 // Leave GPIO26 as an input until a trigger has been selected.
 pinMode(RELAY_PIN,INPUT);
 setLockOutput(false);
 Serial.begin(115200);line.reserve(1024);
 if (DOOR_SENSOR_ENABLED) {
   pinMode(DOOR_SENSOR_PIN, INPUT_PULLUP);
   door.begin(readDoorOpen(), millis());
 }
 if(BUZZER_ENABLED){
  pinMode(BUZZER_PIN,OUTPUT);buzzerOff();
  if(!BUZZER_PASSIVE){
   esp_timer_create_args_t args={};args.callback=buzzerTimeout;args.dispatch_method=ESP_TIMER_TASK;args.name="scan-beep";
   if(esp_timer_create(&args,&buzzerTimer)!=ESP_OK){buzzerTimer=nullptr;Serial.println("ERROR: buzzer timer unavailable; buzzer disabled");}
  }
 }
 storageOk=prefs.begin("rfidbox",false) && mountLendingStorage();
 if(storageOk)storageOk=load();
 if(!storageOk)announce("STORAGE_ERROR");
 if (storageOk) {
   const uint16_t count = prefs.getUShort(STATUS_PIXEL_COUNT_KEY, STATUS_PIXEL_COUNT);
   if (count > 0 && count <= MAX_STATUS_PIXELS) savedPixelCount = count;
 }
 if (savedPixelCount != statusStrip.numPixels()) statusStrip.updateLength(savedPixelCount);
 statusStrip.begin();
 statusStrip.setBrightness(STATUS_PIXEL_BRIGHTNESS);
 statusStrip.clear();
 statusStrip.show();
 String relayTrigger = "off";
 if (storageOk && prefs.isKey("relay_trigger")) {
   relayTrigger = prefs.getString("relay_trigger", "off");
 }
 relayConfigured = relayTrigger == "low" || relayTrigger == "high";
 if (relayConfigured) {
   relayActiveLow = relayTrigger == "low";
   esp_timer_create_args_t args = {};
   args.callback = lockTimeout;
   args.dispatch_method = ESP_TIMER_TASK;
   args.name = "door-lock";
   if (esp_timer_create(&args, &lockTimer) != ESP_OK) {
     lockTimer = nullptr;
     Serial.println("ERROR: door timer unavailable; unlock disabled");
   } else {
     // Preload the idle level before enabling the GPIO output.
     gpio_set_level(static_cast<gpio_num_t>(RELAY_PIN), relayActiveLow ? 1 : 0);
     pinMode(RELAY_PIN, OUTPUT);
     setLockOutput(false);
     Serial.println("Relay trigger: " + relayTrigger);
   }
 } else {
   Serial.println("Relay output off. Use relay_config over USB to set the trigger.");
 }
 SPI.begin(RFID_SCK,RFID_MISO,RFID_MOSI,RFID_SS);
 initializeReader();
#if ENABLE_OLED
 oled.setI2CAddress(OLED_ADDRESS<<1);oled.begin();
#endif
 const char* headers[]={"X-Requested-With","Origin"};server.collectHeaders(headers,2);
 server.on("/",HTTP_GET,[]{server.send_P(200,"text/html; charset=utf-8",WEB_PAGE);});
 server.on("/api/wifi", HTTP_GET, sendWiFiStatus);
 server.on("/api/wifi/scan", HTTP_POST, handleWiFiScan);
 server.on("/api/wifi/connect", HTTP_POST, handleWiFiJoin);
 server.on("/api/admin/card", HTTP_POST, manageRegisteredCard);
 server.on("/api/admin/capture", HTTP_POST, handleCardCapture);
 server.on("/api/admin/strip", HTTP_POST, savePixelCount);
 server.on("/api/state",HTTP_GET,[]{sendBoxState(false);});
 server.on("/api/summary",HTTP_GET,[]{sendBoxState(true);});
 server.on("/mode",HTTP_POST,[]{if(!localPost())return;String v=server.arg("value");if(v!="borrow"&&v!="return"){server.send(400,"text/plain","Invalid mode");return;}if(doorBusy()){server.send(409,"text/plain","請先關門並解除警報");return;}const bool nextReturning=v=="return";if(nextReturning!=returning){returning=nextReturning;cancel("MODE_CHANGED");}server.send(200,"text/plain","OK");});
 server.on("/cancel",HTTP_POST,[]{if(!localPost())return;cancel("CANCELLED");server.send(200,"text/plain","OK");});
 server.on("/clock",HTTP_POST,[]{if(!localPost())return;String s=server.arg("epoch");bool digits=s.length()==10;for(char c:s)digits=digits&&isDigit(c);int64_t n=strtoll(s.c_str(),nullptr,10);if(!digits||n<1704067200||n>2147483647LL){server.send(400,"text/plain","Invalid epoch");return;}const bool automatic=server.arg("automatic")=="1";if(ntpReady.load() || (automatic && epochNow())){server.send(200,"text/plain","OK");return;}if(automatic && (!activeUid.isEmpty() || relayOn.load() || captureRemainingMs())){server.send(409,"text/plain","Device busy");return;}timeval tv;tv.tv_sec=n;tv.tv_usec=0;if(settimeofday(&tv,nullptr)!=0){server.send(500,"text/plain","Clock update failed");return;}if(!automatic)announce("CLOCK_SET");server.send(200,"text/plain","OK");});
 const char* apiPaths[]={"/api/state","/api/summary","/mode","/cancel","/clock"};
 for(const char* path:apiPaths)server.on(path,HTTP_OPTIONS,[]{if(allowBrowserOrigin())server.send(204,"text/plain","");});
 server.onNotFound([]{server.send(404,"text/plain","Not found");});
 stateLock=xSemaphoreCreateMutex();
 if(stateLock){
   server.addMiddleware([](WebServer&, std::function<bool()> next){return server.route(next);});
   if(xTaskCreate(runWeb,"box-http",8192,nullptr,1,nullptr)!=pdPASS)Serial.println("ERROR: HTTP task unavailable");
 }
 networkPrefsOk = networkPrefs.begin("rfidnet", false);
 cloudEnabled = CloudSync::begin();
 WiFi.persistent(false);
 WiFi.mode(WIFI_AP_STA);
 WiFi.setAutoReconnect(false);
 startSetupAp();
 WiFiCredentials storedNetwork{};
 if (networkPrefsOk && networkPrefs.getBytesLength("wifi") == sizeof(storedNetwork) &&
     networkPrefs.getBytes("wifi", &storedNetwork, sizeof(storedNetwork)) == sizeof(storedNetwork) &&
     storedNetwork.ssid[0] && storedNetwork.ssid[32] == '\0' && storedNetwork.password[63] == '\0') {
   savedNetwork = storedNetwork;
   queueWiFiJoin(storedNetwork, false);
 }
 Serial.println("Ready. Manage cards with newline-delimited JSON over USB.");
}
void loop(){
 if(stateLock)xSemaphoreTake(stateLock,portMAX_DELAY);
 updateDoor();
 updateWiFi();
 repairOfflineLoanDueDates();
 updateCloud();
 expireSession();
 resetIdleMessage();
 updateStatusLeds();
 for (uint16_t count = 0; count < 128 && Serial.available(); ++count) {
  char c=Serial.read();if(c=='\r')continue;
  static bool discard=false;
  if(c=='\n'){if(!discard&&line.length())serialCommand(line);line="";discard=false;}
  else if(!discard){if(line.length()<1024)line+=c;else{discard=true;line="";Serial.println("ERROR: line too long");}}
 }
 if (captureArmed && !captureRemainingMs()) captureArmed = false;
 if (!recoverReaderAfterRelaySwitch()) readPresentedCard();
 updateCloudOperation();
#if ENABLE_OLED
 static uint32_t displayAt=0;if(uint32_t(millis()-displayAt)>=300){displayAt=millis();
  int available=0;for(const auto& i:model.items)if(i.borrower.empty())available++;
  oled.clearBuffer();oled.setFont(u8g2_font_5x8_tf);
  oled.drawStr(0,8,returning?"RETURN MODE":"BORROW MODE");
  oled.drawStr(0,19,displayedStatus());
  oled.setCursor(0,30);oled.print("UID ");oled.print(lastUid);
  oled.setCursor(0,41);oled.print("Free ");oled.print(available);oled.print("/");oled.print(model.items.size());
  oled.drawStr(0,52,lockTimer?(relayOn.load()?"UNLOCK OUTPUT: ON":"UNLOCK OUTPUT: OFF"):"LOCK OUTPUT DISABLED");
  oled.drawStr(0,63,activeUid.isEmpty()?"Scan user card":"Scan item");oled.sendBuffer();
 }
#endif
 if(stateLock)xSemaphoreGive(stateLock);
 delay(1);
}
