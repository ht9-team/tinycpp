#!/bin/bash
set -euo pipefail
export PATH="$ANDROID_HOME/cmdline-tools/latest/bin:$ANDROID_HOME/platform-tools:$PATH"
export ANDROID_USER_HOME="$HOME/.android"
export ANDROID_AVD_HOME="$ANDROID_USER_HOME/avd"
mkdir -p "$ANDROID_AVD_HOME"
sdkmanager 'emulator'  'system-images;android-35;google_apis;x86_64'
echo no | avdmanager create avd --force -n tinycpp -p "$ANDROID_AVD_HOME/tinycpp.avd" -k 'system-images;android-35;google_apis;x86_64'
avdmanager list avd
if ! test -f "$ANDROID_AVD_HOME/tinycpp.ini"; then
    test -f "$ANDROID_AVD_HOME/tinycpp.avd/config.ini"
    printf 'avd.ini.encoding=UTF-8\npath=%s/tinycpp.avd\ntarget=android-35\n' "$ANDROID_AVD_HOME" > "$ANDROID_AVD_HOME/tinycpp.ini"
fi
"$ANDROID_HOME/emulator/emulator" -list-avds | grep -Fx tinycpp
sudo chgrp "$(id -gn)" /dev/kvm
sudo chmod g+rw /dev/kvm
"$ANDROID_HOME/emulator/emulator" @tinycpp -no-window -no-audio -no-boot-anim -no-snapshot -gpu swiftshader -no-metrics -camera-back none -camera-front none > build/android/emulator.log 2>&1 &
pid=$!
trap 'tail -40 build/android/emulator.log; timeout 15 adb logcat -d -t 150 > build/android/logcat.txt || true; kill "$pid" || true' EXIT
for attempt in {1..90}; do
    kill -0 "$pid"
    if adb devices | grep -qE 'emulator-[0-9]+[[:space:]]+device'; then break; fi
    sleep 2
done
timeout 10 adb wait-for-device
timeout 240 bash -c 'until adb shell getprop sys.boot_completed | grep -q 1; do sleep 3; done'
adb shell input keyevent 82
adb shell settings put global window_animation_scale 0
adb shell settings put global transition_animation_scale 0
adb shell settings put global animator_duration_scale 0
adb install -r build/android/TinyCPP.apk
python3 tests/android/ui.py
adb exec-out screencap -p >build/android/preview.png
