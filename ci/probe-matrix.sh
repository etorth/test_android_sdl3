#!/usr/bin/env bash
# Diagnostic only (always exits 0): compile src/main.cpp and each probe in ci/probes/ with
# several flag sets, using the same base flags AGP uses. Publishes a pass/fail table, plus the
# stack dump of every compiler crash, as warning annotations.
#
# Usage: ci/probe-matrix.sh <ndk-dir> <api-level>
set -uo pipefail

NDK="${1:?}"
API="${2:?}"
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
CXX="$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/clang++"
OUT="${RUNNER_TEMP:-/tmp}/probe-matrix"
rm -rf "$OUT"
mkdir -p "$OUT"

BASE=(--target="aarch64-none-linux-android$API" -std=c++2c -fPIC -DANDROID -DNDEBUG
      -fdata-sections -ffunction-sections -funwind-tables -fstack-protector-strong
      -no-canonical-prefixes -D_FORTIFY_SOURCE=2 -Wall -Wextra
      -I"$ROOT/src"
      -I"$ROOT/external/SDL/include" -I"$ROOT/external/SDL_image/include"
      -I"$ROOT/external/SDL_mixer/include" -I"$ROOT/external/SDL_ttf/include"
      -I"$ROOT/external/quill/include" -Wno-gnu-zero-variadic-macro-arguments)

FLAGSETS=("-fsyntax-only" "-O0" "-O2" "-O0 -g" "-O2 -g")
SOURCES=("$ROOT"/ci/probes/*.cpp "$ROOT/src/main.cpp" "$ROOT/src/logging.cpp")

escape() { sed -e 's/%/%25/g' -e 's/\r/%0D/g' | awk 'BEGIN { ORS = "%0A" } { print }'; }

TABLE="$(printf '%-34s' 'source')"
for flags in "${FLAGSETS[@]}"; do TABLE+="$(printf ' | %-13s' "$flags")"; done
TABLE+=$'\n'
CRASHES=""

for src in "${SOURCES[@]}"; do
    name="$(basename "$src")"
    TABLE+="$(printf '%-34s' "$name")"
    for flags in "${FLAGSETS[@]}"; do
        tag="${name%.cpp}_$(printf '%s' "$flags" | tr -c 'A-Za-z0-9' '_')"
        log="$OUT/$tag.log"
        # shellcheck disable=SC2086
        if "$CXX" "${BASE[@]}" $flags -c "$src" -o "$OUT/$tag.o" >"$log" 2>&1; then
            result="ok"
        elif grep -qE 'Stack dump:|frontend command failed due to signal|PLEASE submit a bug report' "$log"; then
            result="CRASH"
            if [[ -z "$(printf '%s' "$CRASHES" | grep -F "== $name ")" ]]; then
                CRASHES+="== $name [$flags]"$'\n'
                CRASHES+="$(grep -A 24 -E '^Stack dump:' "$log" | head -n 30)"$'\n'
            fi
        else
            result="error"
            if [[ -z "$(printf '%s' "$CRASHES" | grep -F "== $name ")" ]]; then
                CRASHES+="== $name [$flags] (compile error)"$'\n'
                CRASHES+="$(grep -m 6 -E 'error:' "$log")"$'\n'
            fi
        fi
        TABLE+="$(printf ' | %-13s' "$result")"
        echo "$name [$flags]: $result"
    done
    TABLE+=$'\n'
done

echo
echo "$TABLE"
echo "$CRASHES"

echo "::warning title=C++26 probe matrix::$(printf '%s' "$TABLE" | escape)"
if [[ -n "$CRASHES" ]]; then
    body="$(printf '%s' "$CRASHES" | escape)"
    i=0
    while [[ -n "$body" && $i -lt 4 ]]; do
        i=$((i + 1))
        echo "::warning title=C++26 probe failures (${i})::${body:0:6000}"
        body="${body:6000}"
    done
fi
exit 0
