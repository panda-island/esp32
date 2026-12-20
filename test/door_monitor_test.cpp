#include <assert.h>
#include "DoorMonitor.h"

int main() {
  DoorMonitor door;
  const auto update = [&door](bool open, uint32_t now) { door.update(open, now, 50, 2000, 60000, 30000, 5000); };
  door.begin(false, 0);
  update(true, 100);
  update(false, 140);
  update(false, 190);
  assert(!door.isAlarmActive() && !door.isOpen());

  door.permitOpening(200);
  update(true, 2190); // Debounce crosses the relay deadline.
  update(true, 2240);
  update(true, 4400);
  assert(door.isOpen() && !door.needsClosing() && !door.isAlarmActive());
  update(false, 4410);
  update(false, 4460);
  update(true, 4470);
  update(true, 4520);
  assert(door.isAlarmActive() && door.needsClosing());

  update(false, 4600);
  update(false, 4650);
  assert(door.isAlarmActive() && !door.isOpen());
  door.silenceForcedAlarm();
  assert(!door.isAlarmActive() && !door.needsClosing());

  door.permitOpening(5000);
  update(true, 7000); // Opening at the deadline is unauthorized.
  update(true, 7050);
  update(true, 67049);
  assert(door.isAlarmActive());
  update(true, 67050);
  update(true, 70000);
  assert(!door.isAlarmActive() && door.needsClosing());
  update(false, 70010);
  update(false, 70060);
  update(true, 70070);
  update(true, 70120);
  assert(door.isAlarmActive());
  door.silenceForcedAlarm();
  assert(!door.isAlarmActive() && door.needsClosing());

  DoorMonitor bootOpen;
  bootOpen.begin(true, 0xfffffff0);
  bootOpen.update(true, 34, 50, 2000, 60000, 30000, 5000);
  assert(bootOpen.isAlarmActive() && bootOpen.needsClosing());

  DoorMonitor held;
  const auto hold = [&held](bool open, uint32_t now) { held.update(open, now, 50, 2000, 60000, 30000, 5000); };
  held.begin(false, 0);
  held.permitOpening(100);
  hold(true, 500);
  hold(true, 550);
  assert(held.isAuthorizedOpen() && held.openElapsed(25500) == 25000);
  hold(true, 30500);
  hold(true, 35499);
  assert(held.isAuthorizedOpen() && !held.isAlarmActive());
  hold(true, 35500);
  assert(held.activeAlarm() == DoorMonitor::Alarm::HeldOpen);
  held.silenceForcedAlarm();
  hold(true, 95500);
  assert(held.isAlarmActive());
  hold(false, 95501);
  hold(false, 95551);
  assert(!held.isOpen() && !held.isAuthorizedOpen() && !held.isAlarmActive());

  held.permitOpening(96000);
  hold(true, 96500);
  hold(true, 96550);
  hold(false, 131480); // Closing began before the grace period expired.
  hold(false, 131500);
  hold(false, 131530);
  assert(!held.isOpen() && !held.isAlarmActive());

  held.permitOpening(140000);
  hold(true, 140300);
  hold(true, 140350);
  hold(false, 140400);
  hold(false, 140450);
  assert(!held.isAuthorizedOpen() && !held.isAlarmActive());
  hold(true, 140500);
  hold(true, 140550);
  assert(held.activeAlarm() == DoorMonitor::Alarm::Forced);

  DoorMonitor cancelled;
  cancelled.begin(false, 0);
  cancelled.permitOpening(100);
  cancelled.revokeOpening();
  cancelled.update(true, 150, 50, 2000, 60000, 30000, 5000);
  cancelled.update(true, 200, 50, 2000, 60000, 30000, 5000);
  assert(cancelled.activeAlarm() == DoorMonitor::Alarm::Forced);

  DoorMonitor notOpened;
  notOpened.begin(false, 0);
  notOpened.permitOpening(100);
  notOpened.update(false, 2099, 50, 2000, 60000, 30000, 5000);
  assert(notOpened.hasOpeningPermit());
  notOpened.update(false, 2100, 50, 2000, 60000, 30000, 5000);
  assert(!notOpened.hasOpeningPermit() && !notOpened.isOpen() && !notOpened.isAlarmActive());
}
