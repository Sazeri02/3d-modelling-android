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
# Installation can succeed before boot-time dex optimization and package
# broadcasts complete. Keep a crash trace for a failed instrumentation start.
save_crash_log() {
    local result=$?
    if (( result != 0 )); then
        adb logcat -b crash -d -t 200 | tee "$out/crash.txt" || true
        adb shell dumpsys meminfo -s > "$out/memory.txt" || true
        if (( $(adb shell getprop ro.build.version.sdk | tr -d '\r') >= 30 )); then
            adb shell dumpsys activity exit-info "$pkg" > "$out/exit-info.txt" || true
        fi
        adb logcat -d -t 5000 AndroidRuntime:E ActivityManager:I TestRunner:I lmkd:I lowmemorykiller:I '*:S' > "$out/runner.txt" || true
    fi
}
trap save_crash_log EXIT
adb shell cat /proc/meminfo | sed -n '1,4p' > "$out/boot-memory.txt"
adb install -r "$base/debug/app-debug.apk"
adb install -r "$base/androidTest/debug/app-debug-androidTest.apk"
if (( $(adb shell getprop ro.build.version.sdk | tr -d '\r') >= 31 )); then
    adb shell am wait-for-broadcast-idle
fi
adb shell am instrument -w -r "$pkg.test/androidx.test.runner.AndroidJUnitRunner" | tee "$out/tests.txt"
grep -Eq 'OK \([1-9][0-9]* tests\)' "$out/tests.txt"
for i in 0 1 2 3; do
    adb exec-out run-as "$pkg" cat "cache/template$i.glb" > "$out/template$i.glb"
done
node tools/validate_assets.cjs "$out"/template?.glb
# Require a real Compose editor on both cold start and restart after process loss.
for pass in cold reopened; do
    # A slow startup can return a null accessibility root with exit code 0.
    # Use a fresh dump per pass and require a new file from this process.
    xml="/data/local/tmp/thumbmesh-$$-$pass.xml"
    seen=false
    adb shell am start -S -W "$pkg/.MainActivity"
    for attempt in {1..25}; do
        sleep 2
        adb shell uiautomator dump "$xml" | grep -qi "dumped to" || continue
        adb exec-out cat "$xml" > "$out/$pass.xml"
        if grep -q 'text="Select"' "$out/$pass.xml" && grep -Fq "package=\"$pkg\"" "$out/$pass.xml"; then
            seen=true
            break
        fi
    done
    if ! "$seen"; then echo "Editor not ready on $pass launch"; exit 1; fi
    adb shell rm -f "$xml"
    adb exec-out screencap -p > "$out/$pass.png"
    adb shell input keyevent KEYCODE_HOME
done
