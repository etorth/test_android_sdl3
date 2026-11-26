#!/usr/bin/env bash
# Compile + link ci/smoke.cpp with the patched NDK for each ABI and show what was used.
# Usage: ci/smoke-test.sh <ndk-dir> <api-level> <abi>...
set -euo pipefail

NDK="${1:?}"
API="${2:?}"
shift 2

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
TC="$NDK/toolchains/llvm/prebuilt/linux-x86_64"
OUTDIR="${RUNNER_TEMP:-/tmp}/smoke"
mkdir -p "$OUTDIR"

target_for() {
    case "$1" in
        arm64-v8a) echo "aarch64-linux-android$API" ;;
        armeabi-v7a) echo "armv7a-linux-androideabi$API" ;;
        x86_64) echo "x86_64-linux-android$API" ;;
        x86) echo "i686-linux-android$API" ;;
        *) echo "unknown ABI $1" >&2; exit 1 ;;
    esac
}

for ABI in "$@"; do
    TARGET="$(target_for "$ABI")"
    echo "::group::smoke test $ABI ($TARGET)"
    echo "C++ include search path:"
    echo | "$TC/bin/clang++" --target="$TARGET" -std=c++2c -x c++ -E -v - 2>&1 |
        sed -n '/#include <...> search starts here:/,/End of search list./p'

    "$TC/bin/clang++" --target="$TARGET" -std=c++2c -O2 -fPIC -Wall -Wextra \
        -I"$ROOT/src" -shared -static-libstdc++ -Wl,--no-undefined \
        "$ROOT/ci/smoke.cpp" -o "$OUTDIR/libsmoke-$ABI.so"

    echo "Dynamic dependencies:"
    "$TC/bin/llvm-readelf" -d "$OUTDIR/libsmoke-$ABI.so" | grep NEEDED
    if "$TC/bin/llvm-readelf" -d "$OUTDIR/libsmoke-$ABI.so" | grep -q 'libc++'; then
        echo "::error::smoke library depends on a shared libc++"
        exit 1
    fi
    echo "::endgroup::"
done
echo "Toolchain smoke test passed."
