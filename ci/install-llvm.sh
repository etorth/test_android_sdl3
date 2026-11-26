#!/usr/bin/env bash
# Install clang/lld from apt.llvm.org.
# Usage: ci/install-llvm.sh <llvm-major>
# Prints "version=X.Y.Z" to $GITHUB_OUTPUT (if set).
set -euo pipefail

MAJOR="${1:?usage: install-llvm.sh <llvm-major>}"
CODENAME="$(. /etc/os-release && echo "$VERSION_CODENAME")"

sudo install -d -m 0755 /etc/apt/keyrings
curl -fsSL https://apt.llvm.org/llvm-snapshot.gpg.key | sudo tee /etc/apt/keyrings/apt.llvm.org.asc >/dev/null

repo_line() {
    echo "deb [signed-by=/etc/apt/keyrings/apt.llvm.org.asc] http://apt.llvm.org/${CODENAME}/ llvm-toolchain-${CODENAME}$1 main"
}

# Stable/old-stable branches live in llvm-toolchain-<codename>-<major>; the development
# snapshot (trunk) lives in the unsuffixed llvm-toolchain-<codename>.
repo_line "-${MAJOR}" | sudo tee /etc/apt/sources.list.d/llvm-${MAJOR}.list
sudo apt-get update
if ! apt-cache show "clang-${MAJOR}" >/dev/null 2>&1; then
    echo "clang-${MAJOR} not in the versioned repo; trying the development snapshot repo"
    repo_line "" | sudo tee /etc/apt/sources.list.d/llvm-${MAJOR}.list
    sudo apt-get update
fi

sudo apt-get install -y --no-install-recommends "clang-${MAJOR}" "lld-${MAJOR}" "llvm-${MAJOR}" ninja-build fonts-dejavu-core

# The patched NDK relies on clang-<major> finding libc++ only in the NDK sysroot. A host
# libc++ install would put its headers in front of it.
if [[ -d "/usr/lib/llvm-${MAJOR}/include/c++" ]]; then
    echo "::error::/usr/lib/llvm-${MAJOR}/include/c++ exists (host libc++ installed); it would shadow the Android libc++ headers"
    exit 1
fi

"/usr/lib/llvm-${MAJOR}/bin/clang" --version
VERSION="$("/usr/lib/llvm-${MAJOR}/bin/clang" --version | head -n1 | grep -oE '[0-9]+\.[0-9]+\.[0-9]+' | head -n1)"
echo "Installed LLVM ${VERSION}"
if [[ -n "${GITHUB_OUTPUT:-}" ]]; then
    echo "version=${VERSION}" >>"$GITHUB_OUTPUT"
fi
