# test_android_sdl3

A small SDL3 app for Android, written in C++26 and built into an APK by GitHub Actions.

- **SDL3**: window, renderer, input, and the main loop (`SDL_MAIN_USE_CALLBACKS`)
- **SDL3_image**: loads an animated PNG (APNG) with `IMG_LoadAnimation`
- **SDL3_mixer**: plays looping background music, plus a sound effect on every tap
- **SDL3_ttf**: renders the on-screen HUD text
- **quill 13.0.0** (the vcpkg version): asynchronous logging (`src/logging.*`). Messages go to logcat through quill's `AndroidSink` (tag `sdl3demo`). A small custom sink keeps the last 6 formatted lines, and the HUD shows them, so you can watch quill work without `adb`.

The app shows a rotating APNG spinner. Tap the screen to get a particle burst, a sound and a log line. The HUD shows live stats and recent log output.

### quill on Android

- `quill::Backend::start()` runs in `std::call_once`, so the second `SDL_AppInit` Android can trigger in the same process is safe. The backend is never stopped explicitly; quill's `atexit` handler flushes it.
- `BackendOptions::check_backend_singleton_instance` is turned off. Its POSIX implementation uses a lock file under `/tmp`, which Android apps don't have.
- `error_notifier` sends quill's internal errors to `SDL_LogError`, because the default writes to stderr, which goes nowhere on Android.
- The logger uses `ClockSourceType::System`, as quill's README recommends for Android.
- quill's `LOG_*` macros declare a `static constexpr` local per call site. The app keeps them out of `template for` bodies and calls plain helper functions there, given clang 23's partial support.

## C++26 features used (`src/main.cpp`)

| Feature | Where |
|---|---|
| `std::inplace_vector` | Animation frames, particles, status strings and HUD textures, all with fixed capacity. When the particle container is full, `try_push_back` drops new particles. |
| `std::views::concat` | Joins three ranges for the HUD: the constant title lines, the dynamic status lines and the recent quill log lines. Also joins the frame textures and HUD textures into one cleanup loop. |
| `template for` | Expands over a `std::tuple` of library types to init and quit SDL/IMG/MIX/TTF. Also destructures the `AppConfig` aggregate to log each field, and walks a tuple of heterogeneous `(label, value)` pairs to build the stats line. |

## Toolchain

No released Android NDK supports these features yet, so CI does the following (see `.github/workflows/android.yml`):

1. Installs **LLVM 23** from apt.llvm.org on `ubuntu-26.04`.
2. Patches NDK r28 (`ci/patch-ndk.sh`). Its `clang`/`clang++` become wrappers that run `clang-23` against the NDK sysroot. The NDK's Android runtime libraries (compiler-rt builtins, libunwind) are copied into clang-23's resource directory.
3. Builds **libc++ 23** + libc++abi for Android from llvm-project (`ci/build-libcxx.sh`). It installs them into the NDK sysroot in place of the bundled libc++ (`ci/install-libcxx.sh`). The result is cached between runs.
4. Runs a quick compile/link smoke test of the C++26 features (`ci/smoke-test.sh`). A diagnostic step then compiles each construct in `ci/probes/` plus `src/main.cpp` with several flag sets (`ci/probe-matrix.sh`).
   CI steps report failures as GitHub annotations (`ci/run-logged.sh`).
5. Builds the APK with Gradle/AGP as usual, using `ANDROID_STL=c++_static`.

Feature status as of LLVM 23:

- `template for` (P1306): Clang 23 supports it partially. Destructuring over tuples and aggregates works, and that is the form this app uses. Iterating over constexpr ranges is not supported yet. Clang 23.1.6 also **crashes** on a brace list of class-type objects, whether the loop variable is `auto` or `const auto&`, e.g. `template for (auto p : {std::pair{"a", 1}, std::pair{"b", 2.0}})`. Brace lists of scalars (`{a, b, c}`) work. `ci/probes/` has one file per form, and the CI's "C++26 probe matrix" step reports which forms compile.
- `std::views::concat` (P2542): libc++ has it since 23.
- `std::inplace_vector` (P0843): **libc++ has not implemented it yet.** `src/compat/inplace_vector.hpp` uses the real `<inplace_vector>` when `__cpp_lib_inplace_vector` is defined (e.g. libstdc++ 16). Otherwise it provides a polyfill with the standard name and interface. The HUD shows which one is active.

## Getting the APK

Every successful push to `main` publishes the APK as the **`latest` release**. The previous `latest` release and tag are replaced each time. Download `sdl3-cpp26-demo-<sha>.apk` from the repository's Releases page, or from your phone's browser at `https://github.com/<owner>/<repo>/releases/latest`, and install it. The APK is arm64-v8a only (64-bit ARM) and needs Android 9 (API 28) or newer.

Pushes to other branches and pull requests also build the APK but don't publish it. Get it from the `sdl3-cpp26-demo-apk` artifact on the workflow run page.

The APK is signed with the CI runner's throwaway debug key. Each run uses a different key, so uninstall the previous build before installing a new one.

## Building locally (optional)

```sh
scripts/fetch-deps.sh                 # clones SDL3 + satellites and quill into external/
python3 scripts/gen_assets.py         # writes APNG/WAV/font into android/app/src/main/assets
```

Then build the Android project in `android/` with Gradle. A stock NDK clang will reject `template for`, so the NDK must first be patched as described above.
