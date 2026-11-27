#!/bin/bash
# build + install + start + log (dev loop): android/run.sh [seconds]
export MSYS_NO_PATHCONV=1
# adb: the SDK's platform-tools, else the one on PATH
ADB="${ANDROID_HOME:-$ANDROID_SDK_ROOT}/platform-tools/adb.exe"
[ -f "$ADB" ] || ADB="$(command -v adb)"
[ -n "$ADB" ] || { echo "adb not found: install the SDK's platform-tools or put adb on PATH"; exit 1; }
HERE="$(cd "$(dirname "$0")" && pwd)"
OUT="$(cygpath -m "${TR_OUT:-$HERE/build/last}")"; mkdir -p "$OUT"
powershell -NoProfile -Command "cd '$HERE'; ./build.ps1 -install" 2>&1 | grep -E "error:|FAILED|built|Success" | cut -c1-200
"$ADB" shell am force-stop org.timerun.relooped
"$ADB" shell am start -n org.timerun.relooped/.TimeRunActivity > /dev/null
sleep "${1:-20}"
"$ADB" exec-out screencap -p > "$OUT/screen.png"
"$ADB" pull /sdcard/Android/data/org.timerun.relooped/files/logs/timerun.log "$OUT/phone.log" > /dev/null 2>&1
echo "screen: $OUT/screen.png  log: $OUT/phone.log"
