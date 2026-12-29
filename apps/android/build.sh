#!/bin/bash
set -euo pipefail
export PATH="$ANDROID_HOME/cmdline-tools/latest/bin:$ANDROID_HOME/platform-tools:$PATH"
out=$PWD/build/android
sdk=$ANDROID_HOME
tool=$sdk/build-tools/35.0.0
platform=$sdk/platforms/android-35/android.jar
if [[ ! -x "$tool/d8" || ! -f "$platform" ]]; then
    sdkmanager 'platforms;android-35' 'build-tools;35.0.0'
fi
ndk=$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/linux-x86_64/bin
version=$(awk '/^#define TCPP_VERSION / {gsub(/"/,"",$3); print $3}' version.h)
mkdir -p "$out"/{classes,apk}
for target in arm64-v8a:aarch64 x86_64:x86_64; do
    abi=${target%:*}
    cpu=${target#*:}
    lib="$out/apk/lib/$abi"
    mkdir -p "$lib"
    "$ndk/${cpu}-linux-android24-clang++" -std=c++17 -Wall -Wextra -Werror -Os -fPIC \
        -fno-exceptions -fno-rtti -static-libstdc++ -fvisibility=hidden -shared -Wl,-z,max-page-size=16384 \
        -Wl,--no-undefined -Wl,--exclude-libs,ALL -Wl,-s -I. apps/android/native.cpp \
        libtcpp.cpp tcppmem.cpp tcpptype.cpp tcppmangle.cpp tcpplex.cpp tcpppp.cpp tcppparse.cpp \
        x86_64-gen.cpp tcppelf.cpp -o "$lib/libtinycpp.so"
    "$ndk/llvm-readelf" -d "$lib/libtinycpp.so" > "$out/$abi.dynamic"
    if grep -Fq 'libc++_shared' "$out/$abi.dynamic"; then exit 1; fi
done
javac -encoding UTF-8 --release 8 -classpath "$platform" -d "$out/classes" apps/android/Main.java
"$tool/d8" --lib "$platform" --min-api 24 --output "$out/apk" "$out"/classes/org/ht9/tinycpp/*.class
"$tool/aapt2" link -I "$platform" --manifest apps/android/AndroidManifest.xml --version-name "$version" \
    --version-code "${GITHUB_RUN_NUMBER:-1}" -o "$out/base.apk"
(cd "$out/apk" && zip -q -r "$out/base.apk" classes.dex lib)
"$tool/zipalign" -P 16 -f 4 "$out/base.apk" "$out/aligned.apk"
# Test-only signing material is generated in this runner, never uploaded.
keytool -genkeypair -keystore "$out/test.jks" -storepass android -keypass android -alias tinycpp \
    -keyalg RSA -keysize 2048 -validity 30 -dname 'CN=TinyCPP Actions Test'
"$tool/apksigner" sign --ks "$out/test.jks" --ks-pass pass:android --ks-key-alias tinycpp \
    --out "$out/TinyCPP.apk" "$out/aligned.apk"
"$tool/apksigner" verify --verbose "$out/TinyCPP.apk"
"$tool/aapt2" dump badging "$out/TinyCPP.apk" | sed -n "1,20p"
