#!/bin/sh
# Assemble the sokol Android APK from a CMake build: aapt2, javac, d8,
# zipalign and apksigner. One APK per call; no gradle.

set -eu

usage() {
    echo "usage: $0 <libtic80.so> <out.apk> [application id]" >&2
    echo "  UNSIGNED=1 builds without a signature; otherwise" >&2
    echo "  RELEASE_STORE_PASSWORD and RELEASE_KEY_PASSWORD are required." >&2
    echo "  COMPILERS=<folder> puts clang and rustc in (compilers.sh makes it)." >&2
    echo "  ABI=x86_64 is for an emulator; without it, arm64-v8a." >&2
    exit 2
}

[ $# -ge 2 ] && [ $# -le 3 ] || usage

LIB=$1
OUT=$2
APP=${3:-io.github.pessoa736.ticotico}
ABI=${ABI:-arm64-v8a}
COMPILERS=${COMPILERS:-}

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
HERE=$ROOT/build/android-sokol
SDK=${ANDROID_HOME:-${ANDROID_SDK_ROOT:-}}

[ -n "$SDK" ] || { echo "apk.sh: ANDROID_HOME (or ANDROID_SDK_ROOT) is not set" >&2; exit 1; }

BUILD_TOOLS=${BUILD_TOOLS:-$(ls -d "$SDK"/build-tools/* 2>/dev/null | sort -V | tail -n 1)}
[ -n "${BUILD_TOOLS:-}" ] && [ -d "$BUILD_TOOLS" ] || { echo "apk.sh: no build-tools under $SDK" >&2; exit 1; }

ANDROID_JAR=$SDK/platforms/android-31/android.jar
[ -f "$ANDROID_JAR" ] || { echo "apk.sh: $ANDROID_JAR is missing (install platforms;android-31)" >&2; exit 1; }

AAPT2=$BUILD_TOOLS/aapt2
D8=$BUILD_TOOLS/d8
ZIPALIGN=$BUILD_TOOLS/zipalign
APKSIGNER=$BUILD_TOOLS/apksigner

for tool in "$AAPT2" "$D8" "$ZIPALIGN" "$APKSIGNER"; do
    [ -x "$tool" ] || { echo "apk.sh: $tool is missing" >&2; exit 1; }
done

# The APK's Java classes; the JDK also runs d8.
JAVAC=${JAVAC:-${JAVA_HOME:+$JAVA_HOME/bin/javac}}
JAVAC=${JAVAC:-$(command -v javac || true)}
[ -x "${JAVAC:-}" ] || { echo "apk.sh: javac is missing (a JDK 17 is needed for the documents provider)" >&2; exit 1; }

# The build's library carries symbols and DWARF; gradle-stripped APKs do not.
NDK=${ANDROID_NDK:-$(ls -d "$SDK"/ndk/* 2>/dev/null | sort -V | tail -n 1)}
[ -n "${NDK:-}" ] && [ -d "$NDK" ] || { echo "apk.sh: ANDROID_NDK is not set (needed for llvm-strip)" >&2; exit 1; }

STRIP=$(ls -d "$NDK"/toolchains/llvm/prebuilt/*/bin/llvm-strip 2>/dev/null | head -n 1)
[ -n "${STRIP:-}" ] && [ -x "$STRIP" ] || { echo "apk.sh: llvm-strip is missing under $NDK" >&2; exit 1; }

[ -z "$COMPILERS" ] || [ -s "$COMPILERS/libticollvm.so" ] || { echo "apk.sh: no compilers in $COMPILERS" >&2; exit 1; }
[ -s "$LIB" ] || { echo "apk.sh: the library $LIB is missing or empty" >&2; exit 1; }

# Ticotico's version is the day of its commit. The code Android orders the
# updates by is the commit count: it grows with every version, and Android
# refuses to put an older one over a newer one.
VERSION_NAME=$(TZ=UTC git -C "$ROOT" log -1 --date=format-local:%Y.%m.%d --format='%cd (%h)' --abbrev=7)
VERSION_CODE=$(git -C "$ROOT" rev-list HEAD --count)

[ "$(git -C "$ROOT" rev-parse --is-shallow-repository)" = false ] ||
    { echo "apk.sh: a shallow clone has no commit count; git fetch --unshallow" >&2; exit 1; }

WORK=$(mktemp -d "${TMPDIR:-/tmp}/tic80-apk.XXXXXX")
trap 'rm -rf "$WORK"' EXIT INT TERM

# The provider's authority names the app: one per variant, or the two APKs
# would fight over it.
sed "s/__AUTHORITY__/$APP.documents/" "$HERE/AndroidManifest.xml" > "$WORK/AndroidManifest.xml"

# Android lets an app run a file only from the folder where the installer
# unpacked its libraries, so an APK with the compilers has them unpacked.
if [ -n "$COMPILERS" ]; then
    sed -i 's/android:extractNativeLibs="false"/android:extractNativeLibs="true"/' "$WORK/AndroidManifest.xml"
    grep -q 'extractNativeLibs="true"' "$WORK/AndroidManifest.xml"
fi

"$AAPT2" compile --dir "$HERE/res" -o "$WORK/res.zip"

"$AAPT2" link \
    -o "$WORK/base.apk" \
    -I "$ANDROID_JAR" \
    --manifest "$WORK/AndroidManifest.xml" \
    --min-sdk-version 26 \
    --target-sdk-version 31 \
    --version-code "$VERSION_CODE" \
    --version-name "$VERSION_NAME" \
    --rename-manifest-package "$APP" \
    "$WORK/res.zip"

# The Java classes, as the APK's dex.
mkdir -p "$WORK/classes" "$WORK/dex"
"$JAVAC" -source 8 -target 8 -Xlint:-options -bootclasspath "$ANDROID_JAR" \
    -d "$WORK/classes" "$HERE"/java/com/nesbox/tic/*.java
"$D8" --min-api 26 --lib "$ANDROID_JAR" --output "$WORK/dex" "$WORK"/classes/com/nesbox/tic/*.class
(cd "$WORK/dex" && zip -q "$WORK/base.apk" classes.dex)

LIBS=$WORK/apk/lib/$ABI
mkdir -p "$LIBS"
cp "$LIB" "$LIBS/libtic80.so"
"$STRIP" --strip-unneeded "$LIBS/libtic80.so"

# With extractNativeLibs off, the library is stored and aligned to a 16 KB
# page; unpacked libraries come compressed.
STORE_LIBS=-0

if [ -n "$COMPILERS" ]; then
    cp "$COMPILERS"/lib*.so "$LIBS/"
    STORE_LIBS=-9
fi

(cd "$WORK/apk" && zip -q -r "$STORE_LIBS" "$WORK/base.apk" lib)

"$ZIPALIGN" -f -P 16 4 "$WORK/base.apk" "$WORK/aligned.apk"
"$ZIPALIGN" -c -P 16 4 "$WORK/aligned.apk"

if [ "${UNSIGNED:-0}" = 1 ]; then
    cp "$WORK/aligned.apk" "$OUT"
else
    : "${RELEASE_STORE_PASSWORD:?RELEASE_STORE_PASSWORD is not set}"
    : "${RELEASE_KEY_PASSWORD:?RELEASE_KEY_PASSWORD is not set}"

    STORE=${RELEASE_STORE_FILE:-$ROOT/build/android/my-release-key.keystore}
    ALIAS=${RELEASE_KEY_ALIAS:-alias_name}

    [ -f "$STORE" ] || { echo "apk.sh: the keystore $STORE is missing" >&2; exit 1; }

    "$APKSIGNER" sign --ks "$STORE" --ks-key-alias "$ALIAS" \
        --ks-pass "pass:$RELEASE_STORE_PASSWORD" \
        --key-pass "pass:$RELEASE_KEY_PASSWORD" \
        --out "$OUT" "$WORK/aligned.apk"
    "$APKSIGNER" verify "$OUT"
fi

echo "$OUT: $APP $VERSION_NAME ($VERSION_CODE)"
