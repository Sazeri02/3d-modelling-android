#!/usr/bin/env bash
# Run on a disposable Android emulator with the debug APK and tests built.
set -euo pipefail
cd "$(dirname "$0")/.."
export ANDROID_SERIAL=${ANDROID_SERIAL:-$(adb get-serialno)}
test -n "$ANDROID_SERIAL"
base=app/build/outputs/apk
pkg=com.sazeri.thumbmesh
out=app/build/reports/device
mkdir -p "$out"
adb install -r "$base/debug/app-debug.apk"
adb install -r "$base/androidTest/debug/app-debug-androidTest.apk"
adb shell am instrument -w "$pkg.test/androidx.test.runner.AndroidJUnitRunner" | tee "$out/tests.txt"
grep -Eq 'OK \([1-9][0-9]* tests\)' "$out/tests.txt"
for i in 0 1 2 3; do
    adb exec-out run-as "$pkg" cat "cache/template$i.glb" > "$out/template$i.glb"
done
node tools/validate_assets.cjs "$out"/template?.glb
# Require a real Compose editor on both cold start and restart after process loss.
for pass in cold reopened; do
    adb shell am start -S -W "$pkg/.MainActivity"
    for attempt in {1..25}; do
        sleep 2
        adb shell uiautomator dump /data/local/tmp/thumbmesh.xml >/dev/null || continue
        adb exec-out cat /data/local/tmp/thumbmesh.xml > "$out/$pass.xml"
        if grep -q 'text="Select"' "$out/$pass.xml"; then break; fi
    done
    grep -q 'text="Select"' "$out/$pass.xml"
    adb exec-out screencap -p > "$out/$pass.png"
    adb shell input keyevent KEYCODE_HOME
done
