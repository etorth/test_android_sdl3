#!/usr/bin/env bash
# Build static libc++ + libc++abi for Android from llvm-project sources, using the (patched)
# NDK toolchain. The NDK's own libc++ is too old for std::views::concat (libc++ 23).
#
# Usage: ci/build-libcxx.sh <ndk-dir> <llvm-src-dir> <install-dir> <api-level> <abi>...
# Output: <install-dir>/<abi>/{include/c++/v1, lib/libc++.a, lib/libc++abi.a}
set -euo pipefail

NDK="${1:?}"
SRC="${2:?}"
OUT="${3:?}"
API="${4:?}"
shift 4
[[ $# -gt 0 ]] || { echo "usage: build-libcxx.sh <ndk> <llvm-src> <out> <api> <abi>..."; exit 1; }

BUILD_ROOT="${RUNNER_TEMP:-/tmp}/libcxx-build"

# On a configure failure, show the end of CMake's configure log, which holds the compiler
# and linker output of failed checks.
dump_configure_log() {
    local b="$1" f
    for f in "$b/CMakeFiles/CMakeConfigureLog.yaml" "$b/CMakeFiles/CMakeError.log"; do
        if [[ -f "$f" ]]; then
            echo "===== tail of $f ====="
            tail -n 120 "$f"
        fi
    done
}

for ABI in "$@"; do
    echo "::group::libc++ for $ABI (android-$API)"
    B="$BUILD_ROOT/$ABI"
    rm -rf "$B"
    trap 'dump_configure_log "$B"' ERR
    cmake -G Ninja -S "$SRC/runtimes" -B "$B" \
        -DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake" \
        -DANDROID_ABI="$ABI" \
        -DANDROID_PLATFORM="android-$API" \
        -DANDROID_STL=none \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX="$OUT/$ABI" \
        -DLLVM_ENABLE_RUNTIMES="libcxx;libcxxabi" \
        -DLLVM_ENABLE_PER_TARGET_RUNTIME_DIR=OFF \
        -DLLVM_INCLUDE_TESTS=OFF \
        -DLLVM_INCLUDE_DOCS=OFF \
        -DLIBCXX_CXX_ABI=libcxxabi \
        -DLIBCXX_ABI_NAMESPACE=__ndk1 \
        -DLIBCXX_ENABLE_SHARED=OFF \
        -DLIBCXX_ENABLE_STATIC=ON \
        -DLIBCXX_ENABLE_STATIC_ABI_LIBRARY=OFF \
        -DLIBCXX_USE_COMPILER_RT=ON \
        -DLIBCXX_ENABLE_TIME_ZONE_DATABASE=OFF \
        -DLIBCXX_INSTALL_MODULES=OFF \
        -DLIBCXX_INCLUDE_TESTS=OFF \
        -DLIBCXX_INCLUDE_BENCHMARKS=OFF \
        -DLIBCXX_INCLUDE_DOCS=OFF \
        -DLIBCXXABI_ENABLE_SHARED=OFF \
        -DLIBCXXABI_ENABLE_STATIC=ON \
        -DLIBCXXABI_USE_LLVM_UNWINDER=OFF \
        -DLIBCXXABI_USE_COMPILER_RT=ON \
        -DLIBCXXABI_INCLUDE_TESTS=OFF
    trap - ERR
    cmake --build "$B" -- -k 0
    cmake --install "$B"
    echo "::endgroup::"
    ls -la "$OUT/$ABI/lib"
done
