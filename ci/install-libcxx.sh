#!/usr/bin/env bash
# Replace the NDK sysroot's libc++ (headers + static libs) with the one from build-libcxx.sh.
# Only the static flavour is installed; the app uses ANDROID_STL=c++_static.
#
# Usage: ci/install-libcxx.sh <ndk-dir> <libcxx-install-dir> <abi>...
set -euo pipefail

NDK="${1:?}"
OUT="${2:?}"
shift 2
[[ $# -gt 0 ]] || { echo "usage: install-libcxx.sh <ndk> <libcxx-dir> <abi>..."; exit 1; }

SYSROOT="$NDK/toolchains/llvm/prebuilt/linux-x86_64/sysroot"

triple_for() {
    case "$1" in
        arm64-v8a) echo aarch64-linux-android ;;
        armeabi-v7a) echo arm-linux-androideabi ;;
        x86_64) echo x86_64-linux-android ;;
        x86) echo i686-linux-android ;;
        *) echo "unknown ABI $1" >&2; exit 1 ;;
    esac
}

# Headers are target-independent except __config_site; check that all ABIs agree.
FIRST="$1"
for ABI in "$@"; do
    if ! cmp -s "$OUT/$FIRST/include/c++/v1/__config_site" "$OUT/$ABI/include/c++/v1/__config_site"; then
        echo "::error::__config_site differs between $FIRST and $ABI"
        diff "$OUT/$FIRST/include/c++/v1/__config_site" "$OUT/$ABI/include/c++/v1/__config_site" || true
        exit 1
    fi
done

rm -rf "$SYSROOT/usr/include/c++/v1"
mkdir -p "$SYSROOT/usr/include/c++"
cp -a "$OUT/$FIRST/include/c++/v1" "$SYSROOT/usr/include/c++/v1"
# Remove any per-target __config_site the NDK ships, so only the new one is visible.
find "$SYSROOT/usr/include" -name __config_site -not -path "$SYSROOT/usr/include/c++/v1/*" -print -delete

for ABI in "$@"; do
    LIBDIR="$SYSROOT/usr/lib/$(triple_for "$ABI")"
    cp "$OUT/$ABI/lib/libc++.a" "$LIBDIR/libc++_static.a"
    cp "$OUT/$ABI/lib/libc++abi.a" "$LIBDIR/libc++abi.a"
    echo 'INPUT(-lc++_static -lc++abi)' >"$LIBDIR/libc++.a"
    # Make any accidental use of the old shared libc++ fail loudly.
    rm -f "$LIBDIR/libc++_shared.so" "$LIBDIR/libc++.so"
    echo "Installed libc++ for $ABI into $LIBDIR"
done

grep -E '_LIBCPP_ABI_NAMESPACE|_LIBCPP_ABI_VERSION' "$SYSROOT/usr/include/c++/v1/__config_site" || true
grep -rh -E '^#\s*define _LIBCPP_VERSION ' "$SYSROOT/usr/include/c++/v1" | head -n1 || true
