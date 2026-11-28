cmake_minimum_required(VERSION 3.22)
project(sdl3_cpp26_demo LANGUAGES C CXX)

# Dependencies are cloned into external/ by scripts/fetch-deps.sh.
set(EXTERNAL_DIR "${CMAKE_CURRENT_SOURCE_DIR}/external")
foreach(dep SDL SDL_image SDL_mixer SDL_ttf quill)
    if(NOT EXISTS "${EXTERNAL_DIR}/${dep}/CMakeLists.txt")
        message(FATAL_ERROR "external/${dep} is missing. Run scripts/fetch-deps.sh first.")
    endif()
endforeach()

macro(force_option name value)
    set(${name} ${value} CACHE BOOL "" FORCE)
endmacro()

# --- SDL3 (shared, loaded by SDLActivity) -----------------------------------------------
force_option(SDL_SHARED ON)
force_option(SDL_STATIC OFF)
force_option(SDL_TEST_LIBRARY OFF)
force_option(SDL_TESTS OFF)
force_option(SDL_EXAMPLES OFF)
add_subdirectory("${EXTERNAL_DIR}/SDL" SDL)

# The satellite libraries are built as shared libraries; their third-party
# dependencies (libpng, zlib, freetype) are vendored and linked in statically.
force_option(BUILD_SHARED_LIBS ON)

# --- SDL3_image: PNG through libpng, which is what enables APNG animations ----------
force_option(SDLIMAGE_VENDORED ON)
force_option(SDLIMAGE_DEPS_SHARED OFF)
force_option(SDLIMAGE_PNG ON)
force_option(SDLIMAGE_PNG_LIBPNG ON)
force_option(SDLIMAGE_BACKEND_STB ON)
force_option(SDLIMAGE_AVIF OFF)
force_option(SDLIMAGE_JXL OFF)
force_option(SDLIMAGE_TIF OFF)
force_option(SDLIMAGE_WEBP OFF)
force_option(SDLIMAGE_SAMPLES OFF)
force_option(SDLIMAGE_TESTS OFF)
force_option(SDLIMAGE_INSTALL OFF)
add_subdirectory("${EXTERNAL_DIR}/SDL_image" SDL_image)

# --- SDL3_mixer: WAV only, no external codec sources needed --------------------------
force_option(SDLMIXER_VENDORED ON)
force_option(SDLMIXER_DEPS_SHARED OFF)
force_option(SDLMIXER_WAVE ON)
force_option(SDLMIXER_FLAC OFF)
force_option(SDLMIXER_GME OFF)
force_option(SDLMIXER_MOD OFF)
force_option(SDLMIXER_MP3 OFF)
force_option(SDLMIXER_MIDI OFF)
force_option(SDLMIXER_OPUS OFF)
force_option(SDLMIXER_VORBIS_STB OFF)
force_option(SDLMIXER_VORBIS_VORBISFILE OFF)
force_option(SDLMIXER_WAVPACK OFF)
force_option(SDLMIXER_EXAMPLES OFF)
force_option(SDLMIXER_SAMPLES OFF)
force_option(SDLMIXER_TESTS OFF)
force_option(SDLMIXER_INSTALL OFF)
add_subdirectory("${EXTERNAL_DIR}/SDL_mixer" SDL_mixer)

# --- SDL3_ttf: vendored FreeType only -------------------------------------------------
force_option(SDLTTF_VENDORED ON)
force_option(SDLTTF_HARFBUZZ OFF)
force_option(SDLTTF_PLUTOSVG OFF)
force_option(SDLTTF_SAMPLES OFF)
force_option(SDLTTF_INSTALL OFF)
add_subdirectory("${EXTERNAL_DIR}/SDL_ttf" SDL_ttf)

# --- quill (header-only async logger, v13.0.0 = the vcpkg version) ------------------------
force_option(QUILL_BUILD_EXAMPLES OFF)
force_option(QUILL_BUILD_TESTS OFF)
force_option(QUILL_BUILD_BENCHMARKS OFF)
force_option(QUILL_ENABLE_INSTALL OFF)
add_subdirectory("${EXTERNAL_DIR}/quill" quill)

# --- The application ------------------------------------------------------------------
set(APP_SOURCES src/main.cpp src/logging.cpp)
if(ANDROID)
    # SDLActivity loads libmain.so and calls SDL_main from it.
    add_library(main SHARED ${APP_SOURCES})
    set(APP_TARGET main)
else()
    add_executable(sdl3_cpp26_demo ${APP_SOURCES})
    set(APP_TARGET sdl3_cpp26_demo)
    # Desktop: copy the generated assets next to the executable.
    add_custom_command(TARGET ${APP_TARGET} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
                "${CMAKE_CURRENT_SOURCE_DIR}/android/app/src/main/assets"
                "$<TARGET_FILE_DIR:${APP_TARGET}>/assets")
endif()

target_include_directories(${APP_TARGET} PRIVATE src)
# Set -std directly: the CMake bundled with the Android SDK (3.22) doesn't know CXX_STANDARD 26.
target_compile_options(${APP_TARGET} PRIVATE
    $<$<COMPILE_LANGUAGE:CXX>:-std=c++2c>
    -Wall -Wextra)
target_link_libraries(${APP_TARGET} PRIVATE
    SDL3_ttf::SDL3_ttf
    SDL3_mixer::SDL3_mixer
    SDL3_image::SDL3_image
    SDL3::SDL3
    quill::quill)
if(ANDROID)
    # quill's AndroidSink writes to logcat via __android_log_print.
    target_link_libraries(${APP_TARGET} PRIVATE log)
endif()
