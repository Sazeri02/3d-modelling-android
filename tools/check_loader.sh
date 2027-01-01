#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
: "${ANDROID_SERIAL:?Select the 16 KB Android test device with ANDROID_SERIAL}"
abi=$(adb shell getprop ro.product.cpu.abi | tr -d '\r')
case "$abi" in
    arm64-v8a) triple=aarch64 ;;
    x86_64) triple=x86_64 ;;
    *) echo "Unsupported ABI $abi"; exit 1 ;;
esac
ndk="$ANDROID_HOME/ndk/27.2.12479018/toolchains/llvm/prebuilt/linux-x86_64/bin"
temp=$(mktemp -d)
trap 'rm -rf "$temp"' EXIT
"$ndk/$triple-linux-android26-clang" -O2 -Wl,-z,max-page-size=16384 tools/loader.c -o "$temp/loader" -ldl
unzip -jq app/build/outputs/apk/release/app-release-unsigned.apk "lib/$abi/*.so" -d "$temp"
adb shell mkdir -p /data/local/tmp/thumbmesh-loader
adb push "$temp"/* /data/local/tmp/thumbmesh-loader/
adb shell 'cd /data/local/tmp/thumbmesh-loader && chmod 755 loader && LD_LIBRARY_PATH="$PWD" ./loader'
