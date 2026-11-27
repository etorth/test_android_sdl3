#!/usr/bin/env bash
# Make sure an Android SDK with a working sdkmanager exists, then install the given packages.
# Uses the runner's preinstalled SDK when there is one, otherwise installs the command-line
# tools into ~/android-sdk. Exports ANDROID_HOME / ANDROID_SDK_ROOT and PATH via $GITHUB_ENV
# and $GITHUB_PATH.
#
# Usage: ci/setup-android-sdk.sh <package>...
set -euo pipefail

CMDLINE_TOOLS_ZIP="commandlinetools-linux-11076708_latest.zip"

find_sdkmanager() {
    local sdk="$1" candidate
    for candidate in "$sdk"/cmdline-tools/latest/bin/sdkmanager "$sdk"/cmdline-tools/*/bin/sdkmanager; do
        if [[ -x "$candidate" ]]; then
            echo "$candidate"
            return 0
        fi
    done
    return 1
}

SDK="${ANDROID_HOME:-${ANDROID_SDK_ROOT:-}}"
SDKMANAGER=""
if [[ -n "$SDK" && -d "$SDK" ]]; then
    SDKMANAGER="$(find_sdkmanager "$SDK" || true)"
fi

if [[ -z "$SDKMANAGER" ]]; then
    SDK="$HOME/android-sdk"
    echo "No preinstalled Android SDK with sdkmanager found; installing command-line tools into $SDK"
    mkdir -p "$SDK/cmdline-tools"
    TMP="$(mktemp -d)"
    curl -fsSL -o "$TMP/tools.zip" "https://dl.google.com/android/repository/$CMDLINE_TOOLS_ZIP"
    unzip -q "$TMP/tools.zip" -d "$TMP"
    rm -rf "$SDK/cmdline-tools/latest"
    mv "$TMP/cmdline-tools" "$SDK/cmdline-tools/latest"
    rm -rf "$TMP"
    SDKMANAGER="$SDK/cmdline-tools/latest/bin/sdkmanager"
fi

echo "Android SDK: $SDK"
echo "sdkmanager:  $SDKMANAGER"
"$SDKMANAGER" --version

# Accept licenses (sdkmanager asks once per license; `yes` answers all of them).
yes | "$SDKMANAGER" --sdk_root="$SDK" --licenses >/dev/null || true

if [[ $# -gt 0 ]]; then
    echo "Installing: $*"
    "$SDKMANAGER" --sdk_root="$SDK" --install "$@" | grep -vE '^\[=*\s*\]|^\s*$' || true
    for pkg in "$@"; do
        dir="$SDK/${pkg//;//}"
        if [[ ! -d "$dir" ]]; then
            echo "::error::Android SDK package '$pkg' was not installed ($dir missing)"
            exit 1
        fi
    done
fi

if [[ -n "${GITHUB_ENV:-}" ]]; then
    echo "ANDROID_HOME=$SDK" >>"$GITHUB_ENV"
    echo "ANDROID_SDK_ROOT=$SDK" >>"$GITHUB_ENV"
fi
if [[ -n "${GITHUB_PATH:-}" ]]; then
    dirname "$SDKMANAGER" >>"$GITHUB_PATH"
fi
