#!/bin/bash
set -euo pipefail

xcrun simctl list devices available --json > "$RUNNER_TEMP/iphone-simulators.json"
udid="$(python3 - "$RUNNER_TEMP/iphone-simulators.json" "$SIM_MODEL" <<'PY'
import json, sys
runtimes = json.load(open(sys.argv[1]))["devices"]
for runtime in sorted(runtimes):
    if not runtime.startswith("com.apple.CoreSimulator.SimRuntime.iOS-27"):
        continue
    for device in runtimes[runtime]:
        if device["name"] == sys.argv[2] and device.get("isAvailable"):
            print(device["udid"])
            sys.exit()
raise SystemExit("Required iOS 27 simulator unavailable: " + sys.argv[2])
PY
)"
echo "Selected $SIM_MODEL ($udid)"
xcodebuild -project ios/JieWuSuo.xcodeproj -scheme JieWuSuo -configuration Debug \
  -destination 'generic/platform=iOS Simulator' -derivedDataPath "$RUNNER_TEMP/screenshot-build" \
  CODE_SIGNING_ALLOWED=NO "SWIFT_ACTIVE_COMPILATION_CONDITIONS=APP_STORE_SCREENSHOTS RFID_REMOTE_PUSH" build -quiet
echo "Simulator build finished. Booting $SIM_MODEL"
xcrun simctl boot "$udid"
xcrun simctl bootstatus "$udid" -b
xcrun simctl ui "$udid" appearance light
xcrun simctl status_bar "$udid" override --time '9:41' --dataNetwork wifi --wifiMode active --wifiBars 3 \
  --cellularMode active --cellularBars 4 --batteryState discharging --batteryLevel 100
xcrun simctl install "$udid" "$RUNNER_TEMP/screenshot-build/Build/Products/Debug-iphonesimulator/JieWuSuo.app"
mkdir -p screenshots
for name in 01-Inventory 02-My-Loans 03-History 04-Scan-Item 05-Account; do
  xcrun simctl launch --terminate-running-process "$udid" tw.pandaisland.jiewusuo \
    "--capture-$name" -AppleLanguages '(zh-Hant)' -AppleLocale zh_TW
  sleep 4
  xcrun simctl io "$udid" screenshot "screenshots/$name.png"
done
xcrun simctl ui "$udid" appearance dark
xcrun simctl ui "$udid" content_size accessibility-extra-extra-extra-large
xcrun simctl launch --terminate-running-process "$udid" tw.pandaisland.jiewusuo --capture-04-Scan-Item -AppleLanguages '(zh-Hant)' -AppleLocale zh_TW
sleep 4
xcrun simctl io "$udid" screenshot screenshots/06-Dark-Large-Type.png
