#!/bin/bash
set -euo pipefail
export PATH="$ANDROID_HOME/cmdline-tools/latest/bin:$ANDROID_HOME/platform-tools:$PATH"
sdkmanager 'emulator' 'system-images;android-35;google_apis;x86_64'
echo no | avdmanager create avd --force -n tinycpp -k 'system-images;android-35;google_apis;x86_64'
sudo chgrp "$(id -gn)" /dev/kvm
sudo chmod g+rw /dev/kvm
"$ANDROID_HOME/emulator/emulator" @tinycpp -no-window -no-audio -no-boot-anim -no-snapshot -gpu swiftshader -no-metrics -camera-back none -camera-front none > build/android/emulator.log 2>&1 &
pid=$!
trap 'tail -40 build/android/emulator.log; timeout 15 adb logcat -d -t 150 > build/android/logcat.txt || true; kill "$pid" || true' EXIT
timeout 180 adb wait-for-device
timeout 240 bash -c 'until adb shell getprop sys.boot_completed | grep -q 1; do sleep 3; done'
adb shell input keyevent 82
adb shell settings put global window_animation_scale 0
adb shell settings put global transition_animation_scale 0
adb shell settings put global animator_duration_scale 0
adb install -r build/android/TinyCPP.apk
python3 tests/android/ui.py
adb exec-out screencap -p >build/android/preview.png
