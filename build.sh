#!/bin/bash
# Builds and signs prism.apk. Override NDK, TOOLS or JDK to match your setup (see README).
set -e; cd "$(dirname "$0")"
NDK=${NDK:-~/tools/android-ndk}; TOOLS=${TOOLS:-~/tools/android-mini}; JDK=${JDK:-~/tools/jdk}
[ -e signing.jks ] && [ -e signing.pass ] || { echo "Missing signing.jks or signing.pass (see README)"; exit 1; }
rm -rf build; mkdir -p build
one() { # abi, target, extra flags
    mkdir -p build/lib/$1
    "$NDK"/bin/clang --target=$2 $3 -O3 -ffast-math -flto -fPIC -shared -s -Wall -Wno-misleading-indentation -Wno-unused -Wl,-z,max-page-size=16384 prism.c -o build/lib/$1/libprism.so -landroid -ljnigraphics -llog -lEGL -lGLESv2 -lm
}
one armeabi-v7a armv7a-linux-androideabi26 "-mfpu=neon" & one arm64-v8a aarch64-linux-android26 & one x86_64 x86_64-linux-android26 & wait
export LD_LIBRARY_PATH=$TOOLS/lib:/usr/lib/x86_64-linux-gnu/android
"$TOOLS"/aapt package -f -M AndroidManifest.xml -S res -I "$TOOLS"/android.jar -F build/u.apk; (cd build && "$TOOLS"/aapt add u.apk lib/*/libprism.so >/dev/null)
python3 align.py build/u.apk build/a.apk
"$JDK"/bin/java -cp "$TOOLS"/apksigner.jar:"$TOOLS"/apksig.jar com.android.apksigner.ApkSignerTool sign --ks signing.jks --ks-pass file:signing.pass --out prism.apk build/a.apk
rm -f prism.apk.idsig; ls -l prism.apk build/lib/*/libprism.so
