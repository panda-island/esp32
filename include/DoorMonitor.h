#pragma once
#include <stdint.h>

class DoorMonitor {
public:
  enum class Alarm { None, Forced, HeldOpen };

  void begin(bool open, uint32_t now) {
    rawOpen = open;
    changedAt = now;
  }

  void update(bool open, uint32_t now, uint32_t debounceMs, uint32_t unlockMs, uint32_t alarmMs,
              uint32_t openMs, uint32_t alarmDelayMs) {
    if (open != rawOpen) {
      rawOpen = open;
      changedAt = now;
    }
    if (now - changedAt >= debounceMs && open != doorOpen) {
      doorOpen = open;
      if (open) {
        authorizedOpen = permit && changedAt - permitAt < unlockMs;
        openedAt = changedAt;
        if (!authorizedOpen && alarm == Alarm::None) {
          alarm = Alarm::Forced;
          alarmAt = now;
        }
      } else {
        authorizedOpen = false;
        if (alarm == Alarm::HeldOpen) alarm = Alarm::None;
      }
      permit = false;
    }
    // Let a closing contact settle before deciding whether the open door exceeded its deadline.
    if (rawOpen && doorOpen && authorizedOpen && now - openedAt >= openMs + alarmDelayMs) {
      authorizedOpen = false;
      alarm = Alarm::HeldOpen;
      alarmAt = now;
    }
    if (alarm == Alarm::Forced && now - alarmAt >= alarmMs) alarm = Alarm::None;
    if (permit && !rawOpen && now - permitAt >= unlockMs) permit = false;
  }

  bool isOpen() const { return doorOpen; }
  bool isAuthorizedOpen() const { return authorizedOpen; }
  bool hasOpeningPermit() const { return permit; }
  uint32_t openingTime() const { return openedAt; }
  bool needsClosing() const { return (rawOpen || doorOpen) && !authorizedOpen; }
  Alarm activeAlarm() const { return alarm; }
  bool isAlarmActive() const { return alarm != Alarm::None; }
  uint32_t openElapsed(uint32_t now) const { return now - openedAt; }
  uint32_t alarmElapsed(uint32_t now) const { return now - alarmAt; }
  void silenceForcedAlarm() { if (alarm == Alarm::Forced) alarm = Alarm::None; }
  void revokeOpening() { permit = false; }
  void permitOpening(uint32_t now) {
    permitAt = now;
    permit = true;
  }

private:
  bool rawOpen = false;
  bool doorOpen = false;
  bool authorizedOpen = false;
  bool permit = false;
  Alarm alarm = Alarm::None;
  uint32_t changedAt = 0;
  uint32_t permitAt = 0;
  uint32_t openedAt = 0;
  uint32_t alarmAt = 0;
};
