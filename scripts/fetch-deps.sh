#!/usr/bin/env bash
# Clone SDL3, its satellite libraries (plus only the vendored submodules this project needs)
# and quill into external/.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
EXT="$ROOT/external"

SDL_TAG="${SDL_TAG:-release-3.4.20}"
SDL_IMAGE_TAG="${SDL_IMAGE_TAG:-release-3.4.8}"
SDL_MIXER_TAG="${SDL_MIXER_TAG:-release-3.2.4}"
SDL_TTF_TAG="${SDL_TTF_TAG:-release-3.2.2}"
# Same version as the vcpkg port.
QUILL_TAG="${QUILL_TAG:-v13.0.0}"

mkdir -p "$EXT"

# clone <dir-name> <git-url> <tag>
clone() {
    local name="$1" url="$2" tag="$3" dir="$EXT/$1"
    if [[ -d "$dir/.git" ]]; then
        echo "external/$name already present, skipping"
        return
    fi
    git clone --depth 1 --branch "$tag" "$url" "$dir"
}

submodules() {
    local dir="$EXT/$1"
    shift
    git -C "$dir" submodule update --init --depth 1 "$@" ||
        git -C "$dir" submodule update --init "$@"
}

clone SDL https://github.com/libsdl-org/SDL.git "$SDL_TAG"
clone SDL_image https://github.com/libsdl-org/SDL_image.git "$SDL_IMAGE_TAG"
clone SDL_mixer https://github.com/libsdl-org/SDL_mixer.git "$SDL_MIXER_TAG"
clone SDL_ttf https://github.com/libsdl-org/SDL_ttf.git "$SDL_TTF_TAG"
clone quill https://github.com/odygrd/quill.git "$QUILL_TAG"

# APNG decoding in SDL_image needs libpng (and zlib).
submodules SDL_image external/libpng external/zlib
# SDL_ttf always needs FreeType.
submodules SDL_ttf external/freetype

echo "Dependencies ready in $EXT"
