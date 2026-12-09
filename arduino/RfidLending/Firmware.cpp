#include <Arduino.h>
#include <Adafruit_NeoPixel.h>
#include <SPI.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <ArduinoJson.h>
#include <time.h>
#include <sys/time.h>
#include <esp_timer.h>
#include <driver/gpio.h>
#include <atomic>
#include "Config.h"
#include "Model.h"
#include "WebPage.h"
#if ENABLE_OLED
#include <U8g2lib.h>
U8G2_SSD1306_128X64_NONAME_F_HW_I2C oled(U8G2_R0,U8X8_PIN_NONE,22,21);
#endif
#include <MFRC522.h>
MFRC522 reader(RFID_SS,RFID_RST);
WebServer server(80);
Preferences prefs;
Model model;
struct Event { std::string action,user,item; int64_t at; uint32_t uptime; };
std::vector<Event> events;
String status="READY", activeUid, lastUid, lastScanUid, line;
bool returning=false, readerOk=false, storageOk=false;
bool relayConfigured = false;
bool relayActiveLow = false;
std::atomic<bool> relayOn{false};
esp_timer_handle_t lockTimer=nullptr;
esp_timer_handle_t buzzerTimer=nullptr;
uint32_t lastScanAt=0;
uint32_t successFlashAt=0;
bool successFlashActive = false;
Adafruit_NeoPixel statusStrip(STATUS_PIXEL_COUNT, STATUS_PIXEL_PIN, NEO_GRB + NEO_KHZ800);
constexpr uint32_t RED_ERROR_FLASH_MS = 200;
constexpr uint8_t RED_ERROR_FLASH_COUNT = 3;
uint32_t errorFlashAt = 0;
bool errorFlashActive = false;
int64_t epochNow(){time_t n=time(nullptr);return n>=1704067200 ? int64_t(n):0;}
void announce(const String& s) {
  status = s;
  Serial.println(s);
  if (s == "LOCK_ERROR" || s == "STORAGE_ERROR" || s == "SAVE_FAILED" ||
      s == "UNKNOWN_CARD" || s == "UNKNOWN_ITEM" || s == "NO_USER" ||
      s == "NOT_BORROWED" || s == "WRONG_OWNER" || s == "UNAVAILABLE" ||
      s == "QUOTA_REACHED") {
    errorFlashAt = millis();
    errorFlashActive = true;
  }
}
bool validUid(const String& s){if(s.length()!=8 && s.length()!=14 && s.length()!=20)return false;for(char c:s)if(!isxdigit(static_cast<unsigned char>(c)))return false;return true;}
bool validText(const String& s){if(s.length()<1||s.length()>48)return false;for(char c:s)if(static_cast<unsigned char>(c)<32)return false;return true;}
void encode(JsonDocument& d){
 d["version"]=1; JsonArray ps=d["people"].to<JsonArray>();
 for(const auto& p:model.people){JsonObject o=ps.add<JsonObject>();o["uid"]=p.uid;o["name"]=p.name;o["quota"]=p.quota;}
 JsonArray is=d["items"].to<JsonArray>();
 for(const auto& i:model.items){JsonObject o=is.add<JsonObject>();o["uid"]=i.uid;o["name"]=i.name;o["category"]=i.category;o["borrower"]=i.borrower;o["due"]=i.due;}
 JsonArray es=d["events"].to<JsonArray>();for(const auto& e:events){JsonObject o=es.add<JsonObject>();o["action"]=e.action;o["user"]=e.user;o["item"]=e.item;o["at"]=e.at;o["uptime"]=e.uptime;}
}
bool save(){if(!storageOk)return false;JsonDocument d;encode(d);String s;serializeJson(d,s);return !d.overflowed() && prefs.putString("state",s)==s.length();}
bool load(){
 if(!prefs.isKey("state"))return true;
 String s=prefs.getString("state","");JsonDocument d;
 if(deserializeJson(d,s)||d["version"].as<int>()!=1||!d["people"].is<JsonArray>()||!d["items"].is<JsonArray>()||!d["events"].is<JsonArray>())return false;
 Model next;
 for(JsonObject o:d["people"].as<JsonArray>()){
  String uid=o["uid"].as<String>(), name=o["name"].as<String>();int quota=o["quota"]|0;
  if(!validUid(uid)||!validText(name)||!next.addPerson({uid.c_str(),name.c_str(),quota}))return false;
 }
 for(JsonObject o:d["items"].as<JsonArray>()){
  String uid=o["uid"].as<String>(),name=o["name"].as<String>(),cat=o["category"].as<String>(),owner=o["borrower"].as<String>();int64_t due=o["due"].as<int64_t>();
  if(!validUid(uid)||!validText(name)||!validText(cat)||(!owner.isEmpty()&&next.person(owner.c_str())<0)||due<0||!next.addItem({uid.c_str(),name.c_str(),cat.c_str(),owner.c_str(),due}))return false;
 }
 if(d["events"].size()>20)return false;
 for(JsonObject o:d["events"].as<JsonArray>())events.push_back({o["action"].as<std::string>(),o["user"].as<std::string>(),o["item"].as<std::string>(),o["at"].as<int64_t>(),o["uptime"].as<uint32_t>()});
 model=next;return true;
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
  constexpr uint32_t off = 0;
  static uint32_t displayedColor = off;

  const uint32_t now = millis();
  const bool waitingForUser = readerOk && storageOk && activeUid.isEmpty();
  uint32_t color = !waitingForUser && relayOn.load() ? green : off;

  const uint32_t successElapsed = now - successFlashAt;
  if (successFlashActive && successElapsed >= 6 * 180) successFlashActive = false;
  if (successFlashActive) color = (successElapsed / 180) % 2 == 0 ? green : off;

  const uint32_t errorElapsed = now - errorFlashAt;
  if (errorFlashActive && errorElapsed >= 2 * RED_ERROR_FLASH_MS * RED_ERROR_FLASH_COUNT) {
    errorFlashActive = false;
  }
  if (errorFlashActive) {
    const bool firstHalf = (errorElapsed / RED_ERROR_FLASH_MS) % 2 == 0;
    color = waitingForUser != firstHalf ? red : off;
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
// The timer callback runs independently of the web/reader loop.
void lockTimeout(void*){setLockOutput(false);}
bool unlockDoor(){
 if(!relayConfigured)return true; // allow bench demonstration without a lock
 if(!lockTimer)return false;
 if(relayOn.load())return true; // never extend an existing unlock window
 setLockOutput(true);
 if(esp_timer_start_once(lockTimer,uint64_t(RELAY_MS)*1000)!=ESP_OK){setLockOutput(false);return false;}
 return true;
}
void cancel(const String& msg){activeUid="";announce(msg);}
void scan(const String& uid){
 lastUid=uid;Serial.println("UID: "+uid);
 if(!storageOk){announce("STORAGE_ERROR");return;}
 int p=model.person(uid.c_str());
 if(p>=0){if(!unlockDoor()){cancel("LOCK_ERROR");return;}activeUid=uid;announce("IDENTIFIED");return;}
 if(model.item(uid.c_str())<0){announce("UNKNOWN_CARD");return;}
 if(activeUid.isEmpty()){announce("NO_USER");return;}
 Model before=model;auto priorEvents=events;
 std::string result=model.transact(activeUid.c_str(),uid.c_str(),returning,epochNow(),LOAN_DAYS);
 if(result=="BORROWED"||result=="RETURNED"){
  int pi=model.person(activeUid.c_str()),ii=model.item(uid.c_str());
  if(events.size()>=20)events.erase(events.begin());
  events.push_back({result,model.people[pi].name,model.items[ii].name,epochNow(),millis()/1000});
  if(!save()){model=before;events=priorEvents;announce("SAVE_FAILED");return;}
  activeUid=""; // inventory completion does not extend the unlock window
  startSuccessFlash();
 }
 announce(result.c_str());
}
void serialCommand(const String& input){
 JsonDocument d;if(deserializeJson(d,input)){Serial.println("ERROR: JSON required; see README");return;}
 String cmd=d["cmd"].as<String>();
 if(cmd=="status"){JsonDocument out;encode(out);serializeJson(out,Serial);Serial.println();return;}
 if(cmd=="mode"){String v=d["value"].as<String>();if(v!="borrow"&&v!="return"){Serial.println("ERROR: invalid mode");return;}returning=v=="return";cancel("MODE_CHANGED");return;}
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
 if(cmd=="user")ok=model.addPerson({uid.c_str(),name.c_str(),d["quota"]|3});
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

void setup(){
 // Leave GPIO26 as an input until a trigger has been selected.
 pinMode(RELAY_PIN,INPUT);
 statusStrip.begin();
 statusStrip.setBrightness(STATUS_PIXEL_BRIGHTNESS);
 statusStrip.clear();
 statusStrip.show();
 setLockOutput(false);
 updateStatusLeds();
 Serial.begin(115200);line.reserve(1024);
 if(BUZZER_ENABLED){
  pinMode(BUZZER_PIN,OUTPUT);buzzerOff();
  if(!BUZZER_PASSIVE){
   esp_timer_create_args_t args={};args.callback=buzzerTimeout;args.dispatch_method=ESP_TIMER_TASK;args.name="scan-beep";
   if(esp_timer_create(&args,&buzzerTimer)!=ESP_OK){buzzerTimer=nullptr;Serial.println("ERROR: buzzer timer unavailable; buzzer disabled");}
  }
 }
 storageOk=prefs.begin("rfidbox",false);if(storageOk)storageOk=load();if(!storageOk)announce("STORAGE_ERROR");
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
 SPI.begin(RFID_SCK,RFID_MISO,RFID_MOSI,RFID_SS);reader.PCD_Init();delay(50);
 byte ver=reader.PCD_ReadRegister(MFRC522::VersionReg);readerOk=ver!=0 && ver!=0xFF;
 Serial.printf("RC522 version: 0x%02X (%s)\n",ver,readerOk?"detected":"NOT detected");
#if ENABLE_OLED
 oled.setI2CAddress(OLED_ADDRESS<<1);oled.begin();
#endif
 WiFi.mode(WIFI_AP);if(!WiFi.softAP(AP_SSID,AP_PASSWORD))Serial.println("ERROR: AP start failed");
 Serial.print("Open http://");Serial.println(WiFi.softAPIP());
 const char* headers[]={"X-Requested-With","Origin"};server.collectHeaders(headers,2);
 server.on("/",HTTP_GET,[]{server.send_P(200,"text/html; charset=utf-8",WEB_PAGE);});
 server.on("/api/state",HTTP_GET,[]{if(!allowBrowserOrigin())return;JsonDocument d;encode(d);d["dashboardCors"]=true;d["status"]=status;d["returning"]=returning;d["lastUid"]=lastUid;d["readerOk"]=readerOk;d["clockOk"]=epochNow()>0;d["relayEnabled"]=lockTimer!=nullptr;d["unlockOutput"]=relayOn.load();int p=model.person(activeUid.c_str());d["activeName"]=p>=0?model.people[p].name:"";String out;serializeJson(d,out);server.sendHeader("Cache-Control","no-store");server.send(200,"application/json; charset=utf-8",out);});
 server.on("/mode",HTTP_POST,[]{if(!localPost())return;String v=server.arg("value");if(v!="borrow"&&v!="return"){server.send(400,"text/plain","Invalid mode");return;}returning=v=="return";cancel("MODE_CHANGED");server.send(200,"text/plain","OK");});
 server.on("/cancel",HTTP_POST,[]{if(!localPost())return;cancel("CANCELLED");server.send(200,"text/plain","OK");});
 server.on("/clock",HTTP_POST,[]{if(!localPost())return;String s=server.arg("epoch");bool digits=s.length()==10;for(char c:s)digits=digits&&isDigit(c);int64_t n=strtoll(s.c_str(),nullptr,10);if(!digits||n<1704067200||n>2147483647LL){server.send(400,"text/plain","Invalid epoch");return;}timeval tv;tv.tv_sec=n;tv.tv_usec=0;settimeofday(&tv,nullptr);announce("CLOCK_SET");server.send(200,"text/plain","OK");});
 const char* apiPaths[]={"/api/state","/mode","/cancel","/clock"};
 for(const char* path:apiPaths)server.on(path,HTTP_OPTIONS,[]{if(allowBrowserOrigin())server.send(204,"text/plain","");});
 server.onNotFound([]{server.send(404,"text/plain","Not found");});server.begin();
 Serial.println("Ready. Manage cards with newline-delimited JSON over USB.");
}
void loop(){
 updateStatusLeds();
 server.handleClient();
 while(Serial.available()){
  char c=Serial.read();if(c=='\r')continue;
  static bool discard=false;
  if(c=='\n'){if(!discard&&line.length())serialCommand(line);line="";discard=false;}
  else if(!discard){if(line.length()<1024)line+=c;else{discard=true;line="";Serial.println("ERROR: line too long");}}
 }
 if(readerOk&&reader.PICC_IsNewCardPresent()&&reader.PICC_ReadCardSerial()){
  String uid;for(byte i=0;i<reader.uid.size;i++){if(reader.uid.uidByte[i]<16)uid+='0';uid+=String(reader.uid.uidByte[i],HEX);}uid.toUpperCase();
  reader.PICC_HaltA();reader.PCD_StopCrypto1();
  if(uid!=lastScanUid||uint32_t(millis()-lastScanAt)>=REPEAT_MS){lastScanUid=uid;lastScanAt=millis();beepOnce();scan(uid);}
 }
#if ENABLE_OLED
 static uint32_t displayAt=0;if(uint32_t(millis()-displayAt)>=300){displayAt=millis();
  int available=0;for(const auto& i:model.items)if(i.borrower.empty())available++;
  oled.clearBuffer();oled.setFont(u8g2_font_5x8_tf);
  oled.drawStr(0,8,returning?"RETURN MODE":"BORROW MODE");
  oled.drawStr(0,19,status.c_str());
  oled.setCursor(0,30);oled.print("UID ");oled.print(lastUid);
  oled.setCursor(0,41);oled.print("Free ");oled.print(available);oled.print("/");oled.print(model.items.size());
  oled.drawStr(0,52,lockTimer?(relayOn.load()?"UNLOCK OUTPUT: ON":"UNLOCK OUTPUT: OFF"):"LOCK OUTPUT DISABLED");
  oled.drawStr(0,63,activeUid.isEmpty()?"Scan user card":"Scan item");oled.sendBuffer();
 }
#endif
}
