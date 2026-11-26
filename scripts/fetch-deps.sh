#!/usr/bin/env bash
# Clone SDL3 and its satellite libraries (plus only the vendored submodules this project
# needs) into external/.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
EXT="$ROOT/external"

SDL_TAG="${SDL_TAG:-release-3.4.20}"
SDL_IMAGE_TAG="${SDL_IMAGE_TAG:-release-3.4.8}"
SDL_MIXER_TAG="${SDL_MIXER_TAG:-release-3.2.4}"
SDL_TTF_TAG="${SDL_TTF_TAG:-release-3.2.2}"

mkdir -p "$EXT"

clone() {
    local repo="$1" tag="$2" dir="$EXT/$1"
    if [[ -d "$dir/.git" ]]; then
        echo "external/$repo already present, skipping"
        return
    fi
    git clone --depth 1 --branch "$tag" "https://github.com/libsdl-org/$repo.git" "$dir"
}

submodules() {
    local dir="$EXT/$1"
    shift
    git -C "$dir" submodule update --init --depth 1 "$@" ||
        git -C "$dir" submodule update --init "$@"
}

clone SDL "$SDL_TAG"
clone SDL_image "$SDL_IMAGE_TAG"
clone SDL_mixer "$SDL_MIXER_TAG"
clone SDL_ttf "$SDL_TTF_TAG"

# APNG decoding in SDL_image needs libpng (and zlib).
submodules SDL_image external/libpng external/zlib
# SDL_ttf always needs FreeType.
submodules SDL_ttf external/freetype

echo "Dependencies ready in $EXT"
