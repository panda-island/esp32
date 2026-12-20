#!/usr/bin/env bash
set -euo pipefail
for name in APPLE_DISTRIBUTION_P12 APPLE_DISTRIBUTION_PASSWORD APPLE_PROVISIONING_PROFILE ASC_API_PRIVATE_KEY ASC_KEY_ID ASC_ISSUER_ID RFID_READ_TOKEN; do
  if [[ -z "${!name:-}" ]]; then
    echo "::error::Set $name before running TestFlight."
    exit 1
  fi
done
work="$(mktemp -d "$RUNNER_TEMP/testflight.XXXXXX")"
keychain="$work/build.keychain-db"
resource="ios/JieWuSuo/PrivateConnection.plist"
umask 077
cleanup() {
  rm -f "$resource"
  security delete-keychain "$keychain" >/dev/null 2>&1 || true
  rm -rf "$work"
}
trap cleanup EXIT

printf '%s' "$APPLE_DISTRIBUTION_P12" | base64 -D > "$work/distribution.p12"
printf '%s' "$APPLE_PROVISIONING_PROFILE" | base64 -D > "$work/app.mobileprovision"
mkdir -p "$work/keys"
printf '%s\n' "$ASC_API_PRIVATE_KEY" > "$work/keys/AuthKey_$ASC_KEY_ID.p8"
security cms -D -i "$work/app.mobileprovision" > "$work/profile.plist"
export TESTFLIGHT_WORK="$work"
python3 - <<'PY'
import datetime
import os
import plistlib
import re
from pathlib import Path

work = Path(os.environ["TESTFLIGHT_WORK"])
with (work / "profile.plist").open("rb") as file:
    profile = plistlib.load(file)
team = profile["TeamIdentifier"][0]
bundle = "tw.pandaisland.jiewusuo"
ent = profile["Entitlements"]
assert profile["ExpirationDate"] > datetime.datetime.now(datetime.timezone.utc).replace(tzinfo=None), "Provisioning profile expired"
assert ent.get("application-identifier") == f"{team}.{bundle}", "Profile bundle ID differs from the app"
assert ent.get("aps-environment") == "production", "Regenerate the App Store Connect profile after enabling Push Notifications"
assert not profile.get("ProvisionedDevices") and not profile.get("ProvisionsAllDevices") and not ent.get("get-task-allow"), "Use an App Store Connect distribution profile"
assert re.fullmatch(r"[A-Za-z0-9_-]{24,256}", os.environ["RFID_READ_TOKEN"]), "Invalid RFID read token format"
with open("ios/JieWuSuo/PrivateConnection.plist", "wb") as file:
    plistlib.dump({"read_token": os.environ["RFID_READ_TOKEN"]}, file)
with (work / "export.plist").open("wb") as file:
    plistlib.dump({"method": "app-store-connect", "teamID": team, "signingStyle": "manual",
                   "signingCertificate": "Apple Distribution", "manageAppVersionAndBuildNumber": False,
                   "provisioningProfiles": {bundle: profile["UUID"]}}, file)
PY
profile_id="$(plutil -extract UUID raw "$work/profile.plist")"
team="$(plutil -extract TeamIdentifier.0 raw "$work/profile.plist")"
keychain_password="$(openssl rand -hex 32)"
security create-keychain -p "$keychain_password" "$keychain"
security set-keychain-settings -lut 21600 "$keychain"
security unlock-keychain -p "$keychain_password" "$keychain"
security import "$work/distribution.p12" -P "$APPLE_DISTRIBUTION_PASSWORD" -A -t cert -f pkcs12 -k "$keychain"
security list-keychains -d user -s "$keychain" "$HOME/Library/Keychains/login.keychain-db"
security set-key-partition-list -S apple-tool:,apple:,codesign: -s -k "$keychain_password" "$keychain"
profiles="$HOME/Library/Developer/Xcode/UserData/Provisioning Profiles"
mkdir -p "$profiles"
cp "$work/app.mobileprovision" "$profiles/$profile_id.mobileprovision"

# The bundle and both build workflows take the release version from App.xcconfig.
version="$(sed -n 's/^MARKETING_VERSION = //p' ios/App.xcconfig)"
build="$GITHUB_RUN_NUMBER.$GITHUB_RUN_ATTEMPT"
echo "TestFlight version $version (build $build)"
xcodebuild -project ios/JieWuSuo.xcodeproj -scheme JieWuSuo -configuration Release \
  -destination 'generic/platform=iOS' -archivePath "$work/JieWuSuo.xcarchive" \
  DEVELOPMENT_TEAM="$team" CODE_SIGN_STYLE=Manual CODE_SIGN_IDENTITY="Apple Distribution" \
  PROVISIONING_PROFILE_SPECIFIER="$profile_id" CODE_SIGN_ENTITLEMENTS=TestFlight.entitlements \
  SWIFT_ACTIVE_COMPILATION_CONDITIONS=RFID_REMOTE_PUSH MARKETING_VERSION="$version" CURRENT_PROJECT_VERSION="$build" archive
xcodebuild -exportArchive -archivePath "$work/JieWuSuo.xcarchive" -exportPath "$work/export" \
  -exportOptionsPlist "$work/export.plist"
app="$work/JieWuSuo.xcarchive/Products/Applications/JieWuSuo.app"
test -f "$app/PrivateConnection.plist"
plutil -lint "$app/PrivacyInfo.xcprivacy"
test "$(plutil -extract CFBundleShortVersionString raw "$app/Info.plist")" = "$version"
test "$(plutil -extract CFBundleVersion raw "$app/Info.plist")" = "$build"
test "$(plutil -extract MinimumOSVersion raw "$app/Info.plist")" = 17.0
test "$(plutil -extract ITSAppUsesNonExemptEncryption raw -expect bool "$app/Info.plist")" = false
codesign -d --entitlements :- "$app" > "$work/signed-entitlements.plist"
test "$(plutil -extract aps-environment raw "$work/signed-entitlements.plist")" = production
if [[ "${UPLOAD_TO_APP_STORE:-true}" != true ]]; then
  echo "Production push signing and App Store export verified."
  exit 0
fi
API_PRIVATE_KEYS_DIR="$work/keys" xcrun altool --upload-app -f "$work/export/JieWuSuo.ipa" \
  --type ios --apiKey "$ASC_KEY_ID" --apiIssuer "$ASC_ISSUER_ID"
