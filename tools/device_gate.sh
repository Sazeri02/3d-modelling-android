#!/usr/bin/env bash
# Run after android_gate.sh on a disposable Android emulator.
set -euo pipefail
cd "$(dirname "$0")/.."
export ANDROID_SERIAL=${ANDROID_SERIAL:-$(adb get-serialno)}
test -n "$ANDROID_SERIAL"
base=app/build/outputs/apk
pkg=com.sazeri.thumbmesh
out=app/build/reports/device
debug="$base/debug/app-debug.apk"
runner="$base/androidTest/debug/app-debug-androidTest.apk"
release="$base/release/app-release-unsigned.apk"
temp=
if (( $# )); then
    [[ $# == 1 && $1 == --with-release ]] || { echo "Usage: $0 [--with-release]"; exit 2; }
    [[ $ANDROID_SERIAL == emulator-* && $(adb shell 'getprop ro.kernel.qemu; getprop ro.boot.qemu' | tr -d '\r\n') == *1* ]] ||
        { echo "Select a disposable emulator"; exit 1; }
    packages=$(adb shell pm list packages | tr -d '\r')
    grep -Fxq 'package:android' <<<"$packages"
    if grep -Fxq -e "package:$pkg" -e "package:$pkg.test" <<<"$packages"; then
        echo "Use a fresh emulator without ThumbMesh or its test runner"
        exit 1
    fi
fi
mkdir -p "$out"
# Installation can succeed before boot-time dex optimization and package
# broadcasts complete. Keep a crash trace for a failed instrumentation start.
save_crash_log() {
    local result=$?
    if [[ -n $temp ]]; then rm -rf -- "$temp"; fi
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
if (( $# )); then
    # Sign all three APKs with the same short-lived identity, outside build outputs.
    temp=$(mktemp -d)
    signer="$ANDROID_HOME/build-tools/35.0.0/apksigner"
    keytool -genkeypair -keystore "$temp/test.p12" -storetype PKCS12 -alias emulator \
        -storepass ephemeral -keypass ephemeral -keyalg RSA -keysize 2048 -validity 2 \
        -dname "CN=Disposable ThumbMesh emulator"
    for apk in "$debug" "$runner" "$release"; do
        target="$temp/$(basename "$apk")"
        "$signer" sign --ks "$temp/test.p12" --ks-pass pass:ephemeral --out "$target" "$apk"
        "$signer" verify "$target"
    done
    debug="$temp/$(basename "$debug")"
    runner="$temp/$(basename "$runner")"
    release="$temp/$(basename "$release")"
fi

run_suite() {
    if (( $(adb shell getprop ro.build.version.sdk | tr -d '\r') >= 31 )); then
        adb shell am wait-for-broadcast-idle
    fi
    adb shell am instrument -w -r -e captureTemplates true "$pkg.test/androidx.test.runner.AndroidJUnitRunner" |
        python3 tools/device_exports.py "$out" app/build/reports/unsigned-build.json "$@"
    python3 tools/device_results.py "$out/tests.txt"
    node tools/validate_assets.cjs "$out"/template{0,1,2,3}.glb
}

sdk=$(adb shell getprop ro.build.version.sdk | tr -d '\r')
[[ $sdk =~ ^[0-9]+$ ]]
adb install -r "$debug"
adb install -r "$runner"
run_suite
check_history() {
    # Only fresh emulators have a run-specific history. Never attribute a
    # developer's previous app crashes to a debug-only test run.
    if [[ -n $temp ]] && (( sdk >= 30 )); then
        adb shell dumpsys activity exit-info "$pkg" > "$out/$1-exits.txt"
        python3 tools/device_health.py exits "$out/$1-exits.txt"
    fi
}

check_editor() {
    local pass xml seen attempt pid after previous=
    check_history suite
    # Require a real Compose editor on both cold start and restart after process loss.
    for pass in cold reopened; do
        # A slow startup can return a null accessibility root with exit code 0.
        # Use a fresh dump per pass and require a new file from this process.
        xml="/data/local/tmp/thumbmesh-$$-$pass.xml"
        seen=false
        adb shell am start -S -W "$pkg/.MainActivity" | tee "$out/$pass-start.txt"
        grep -Eq '^Status: ok[[:space:]]*$' "$out/$pass-start.txt"
        pid=$(adb shell pidof "$pkg" | tr -d '\r')
        [[ $pid =~ ^[1-9][0-9]*$ && $pid != "$previous" ]] ||
            { echo "Expected a fresh app process on $pass launch"; exit 1; }
        previous=$pid
        for attempt in {1..25}; do
            sleep 2
            adb shell uiautomator dump "$xml" | grep -qi "dumped to" || continue
            adb exec-out cat "$xml" > "$out/$pass.xml"
            if python3 tools/device_health.py editor "$out/$pass.xml"; then
                seen=true
                break
            fi
        done
        if ! "$seen"; then echo "Editor not ready on $pass launch"; exit 1; fi
        adb shell rm -f "$xml"
        adb exec-out screencap -p > "$out/$pass.png"
        after=$(adb shell pidof "$pkg" | tr -d '\r')
        echo "$pass PID before UI capture $pid after $after" | tee "$out/$pass-process.txt"
        [[ $pid == "$after" ]] || { echo "Process changed during $pass launch"; exit 1; }
        adb shell input keyevent KEYCODE_HOME
        check_history "$pass"
    done
}
check_editor

if [[ -n $temp ]]; then
    # Preserve the debug project and force-stop before the in-place update.
    out="$out/release"
    mkdir -p "$out"
    adb shell am force-stop "$pkg"
    adb install -r "$release"
    adb shell dumpsys package "$pkg" | tr -d '\r' | grep -E 'versionCode=|versionName=|pkgFlags=' | tee "$out/package.txt"
    grep -q 'pkgFlags=' "$out/package.txt"
    if grep -qw DEBUGGABLE "$out/package.txt"; then echo "Debuggable release"; exit 1; fi
    installed=$(adb shell pm path "$pkg" | tr -d '\r')
    [[ $installed == package:*/base.apk && $installed != *$'\n'* ]]
    local_hash=$(sha256sum "$release" | cut -d' ' -f1)
    adb shell sha256sum "${installed#package:}" | tee "$out/installed.txt"
    echo "$local_hash  signed test APK" >"$out/expected.txt"
    test "$(cut -d' ' -f1 "$out/installed.txt")" = "$local_hash"
    run_suite "$out/.."
    check_editor
fi
