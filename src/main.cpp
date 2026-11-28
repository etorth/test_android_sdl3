// SDL3 demo for Android (also builds on desktop).
//
// Libraries:
//   * SDL3        - window, renderer, events, main loop (SDL_MAIN_USE_CALLBACKS)
//   * SDL3_image  - loads an animated PNG (APNG) with IMG_LoadAnimation
//   * SDL3_mixer  - looping background music track + a sound effect on every tap
//   * SDL3_ttf    - renders the HUD text
//   * quill       - async logging to logcat, with the last few lines also shown in the HUD
//                   (see logging.hpp)
//
// C++26 features:
//   * std::inplace_vector - fixed-capacity, allocation-free containers (animation frames,
//                           particles, HUD lines, log lines). try_push_back() drops particles
//                           when full.
//   * std::views::concat  - joins the static title lines, the dynamic status lines and the
//                           recent log lines for the HUD, and frame and HUD textures for cleanup.
//   * template for        - expansion statements over a tuple of library types (init/quit),
//                           over an aggregate (logs every config field), and over a tuple
//                           of heterogeneous (label, value) pairs (the stats line).

#define SDL_MAIN_USE_CALLBACKS 1
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <SDL3_image/SDL_image.h>
#include <SDL3_mixer/SDL_mixer.h>
#include <SDL3_ttf/SDL_ttf.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <format>
#include <ranges>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

#include "quill/Backend.h"

#include "compat/inplace_vector.hpp"
#include "logging.hpp"

namespace
{
constexpr std::size_t kMaxFrames    = 64;
constexpr std::size_t kMaxSparkles  = 96;
constexpr std::size_t kMaxStatus    = 6;
constexpr std::size_t kMaxHudLines  = 16; // title + status + log lines
constexpr int         kBurstSize    = 16;

constexpr std::array<std::string_view, 2> kTitleLines{
    "SDL3 + C++26 + quill on Android",
    "inplace_vector | views::concat | template for",
};

// Set up in SDL_AppInit before anything else, and kept for the life of the process.
demo::Logging g_logging;
quill::Logger* g_log = nullptr;

#if SDL3DEMO_INPLACE_VECTOR_POLYFILL
constexpr std::string_view kInplaceVectorImpl = "std::inplace_vector: polyfill (libc++ lacks P0843)";
#else
constexpr std::string_view kInplaceVectorImpl = "std::inplace_vector: native standard library";
#endif

constexpr const char* kAnimationFile = "spinner.png"; // APNG
constexpr const char* kFontFile      = "DejaVuSans.ttf";
constexpr const char* kTapSoundFile  = "tap.wav";
constexpr const char* kMusicFile     = "music.wav";

struct Frame
{
    SDL_Texture* texture  = nullptr;
    Uint64       delay_ms = 0;
};

struct Sparkle
{
    float x, y;
    float vx, vy;
    float life;
    float r, g, b;
};

struct TextLine
{
    SDL_Texture* texture = nullptr;
    float        w       = 0.0f;
    float        h       = 0.0f;
};

// Plain aggregate: `template for` can destructure it field by field.
struct AppConfig
{
    int   window_w   = 1280;
    int   window_h   = 720;
    float music_gain = 0.35f;
    bool  vsync      = true;
};

constexpr std::array<std::string_view, 4> kConfigFieldNames{"window_w", "window_h", "music_gain", "vsync"};

struct AppState
{
    AppConfig cfg;

    SDL_Window*   window   = nullptr;
    SDL_Renderer* renderer = nullptr;
    TTF_Font*     font     = nullptr;
    MIX_Mixer*    mixer    = nullptr;
    MIX_Audio*    tap      = nullptr;
    MIX_Audio*    music    = nullptr;
    MIX_Track*    music_track = nullptr;

    std::inplace_vector<Frame, kMaxFrames>         frames;
    std::inplace_vector<Sparkle, kMaxSparkles>     sparkles;
    std::inplace_vector<std::string, kMaxStatus>   status;
    std::inplace_vector<TextLine, kMaxHudLines>    hud;
    demo::LogLines                                 log_lines; // copy of HudLogSink's buffer
    std::uint64_t                                  log_seen = 0;

    int         anim_w        = 0;
    int         anim_h        = 0;
    std::size_t current_frame = 0;
    Uint64      frame_started = 0;

    Uint64 last_tick  = 0;
    Uint64 fps_timer  = 0;
    int    fps_frames = 0;
    int    fps        = 0;
    int    taps       = 0;
    int    dropped    = 0;
    bool   hud_dirty  = true;
};

// ---------------------------------------------------------------------------------------
// Library lifetime: one type per library, iterated with `template for` over a tuple.
// ---------------------------------------------------------------------------------------
struct SdlLib
{
    static constexpr const char* name = "SDL3";
    static bool init() { return SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO); }
    static void quit() { SDL_Quit(); }
    static int version() { return SDL_GetVersion(); }
};

struct ImageLib
{
    static constexpr const char* name = "SDL3_image";
    static bool init() { return true; } // SDL3_image needs no global init
    static void quit() {}
    static int version() { return IMG_Version(); }
};

struct MixerLib
{
    static constexpr const char* name = "SDL3_mixer";
    static bool init() { return MIX_Init(); }
    static void quit() { MIX_Quit(); }
    static int version() { return MIX_Version(); }
};

struct TtfLib
{
    static constexpr const char* name = "SDL3_ttf";
    static bool init() { return TTF_Init(); }
    static void quit() { TTF_Quit(); }
    static int version() { return TTF_Version(); }
};

using Libraries         = std::tuple<SdlLib, ImageLib, MixerLib, TtfLib>;
using LibrariesReversed = std::tuple<TtfLib, MixerLib, ImageLib, SdlLib>;

// quill's LOG_* macros declare a static local at each call site. They are kept in plain
// helper functions rather than inside `template for` bodies, because clang 23's expansion
// statement support is still partial (see stats_line).
void log_library(const char* name, int version, bool ok)
{
    if (ok) {
        LOG_INFO(g_log, "{} {}.{}.{} ready", name, SDL_VERSIONNUM_MAJOR(version), SDL_VERSIONNUM_MINOR(version),
                 SDL_VERSIONNUM_MICRO(version));
    } else {
        LOG_ERROR(g_log, "{} {}.{}.{} init FAILED: {}", name, SDL_VERSIONNUM_MAJOR(version),
                  SDL_VERSIONNUM_MINOR(version), SDL_VERSIONNUM_MICRO(version), SDL_GetError());
    }
}

void log_text(std::string_view text)
{
    LOG_INFO(g_log, "{}", text);
}

bool init_libraries()
{
    bool all_ok = true;
    template for (auto lib : Libraries{}) {
        const bool ok = all_ok && lib.init();
        log_library(lib.name, lib.version(), ok);
        all_ok = ok;
    }
    return all_ok;
}

void quit_libraries()
{
    template for (auto lib : LibrariesReversed{}) {
        lib.quit();
    }
}

void log_config(const AppConfig& cfg)
{
    std::size_t index = 0;
    template for (const auto& field : cfg) {
        log_text(std::format("config.{} = {}", kConfigFieldNames[index++], field));
    }
}

// The values have different types (int, std::size_t, std::string_view). Each one gets its
// own instantiation of the loop body.
//
// Note: a brace list of class objects, `template for (auto item : {std::pair{...}, ...})`
// (by value or const&), crashes clang 23.1.6 in Sema::ActOnCXXExpansionStmtPattern, so the
// pairs go in a tuple.
std::string stats_line(const AppState& s)
{
    const std::tuple items{std::pair{"fps", s.fps},
                           std::pair{"taps", s.taps},
                           std::pair{"frame", s.current_frame},
                           std::pair{"audio", std::string_view{s.mixer ? "on" : "off"}}};
    std::string line;
    template for (const auto& item : items) {
        if (!line.empty()) {
            line += "   ";
        }
        line += std::format("{}: {}", item.first, item.second);
    }
    return line;
}

// ---------------------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------------------
std::string asset_path(const char* name)
{
#if defined(SDL_PLATFORM_ANDROID)
    return name; // SDL_IOFromFile reads relative paths from the APK's assets/ folder
#else
    const char* base = SDL_GetBasePath();
    return std::string(base ? base : "") + "assets/" + name;
#endif
}

std::array<float, 3> hue_to_rgb(float h)
{
    const auto channel = [h](float offset) {
        const float k = std::fmod(h * 6.0f + offset, 6.0f);
        return 1.0f - std::max(0.0f, std::min({k, 4.0f - k, 1.0f}));
    };
    return {channel(5.0f), channel(3.0f), channel(1.0f)};
}

void load_animation(AppState& s)
{
    IMG_Animation* anim = IMG_LoadAnimation(asset_path(kAnimationFile).c_str());
    if (!anim) {
        LOG_ERROR(g_log, "IMG_LoadAnimation({}) failed: {}", kAnimationFile, SDL_GetError());
        return;
    }

    s.anim_w = anim->w;
    s.anim_h = anim->h;
    for (const int i : std::views::iota(0, anim->count) | std::views::take(static_cast<int>(kMaxFrames))) {
        if (SDL_Texture* tex = SDL_CreateTextureFromSurface(s.renderer, anim->frames[i])) {
            const int delay = anim->delays[i] > 0 ? anim->delays[i] : 100;
            s.frames.push_back(Frame{tex, static_cast<Uint64>(delay)});
        }
    }
    LOG_INFO(g_log, "APNG {}: {}x{}, {} frames (kept {})", kAnimationFile, anim->w, anim->h, anim->count,
             s.frames.size());
    IMG_FreeAnimation(anim);
    s.frame_started = SDL_GetTicks();
}

void load_font(AppState& s, int short_side_px)
{
    const float pt = std::clamp(static_cast<float>(short_side_px) / 34.0f, 16.0f, 56.0f);
    s.font         = TTF_OpenFont(asset_path(kFontFile).c_str(), pt);
    if (!s.font) {
        LOG_ERROR(g_log, "TTF_OpenFont({}) failed: {}", kFontFile, SDL_GetError());
    }
}

void load_audio(AppState& s)
{
    s.mixer = MIX_CreateMixerDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, nullptr);
    if (!s.mixer) {
        LOG_ERROR(g_log, "MIX_CreateMixerDevice failed: {}", SDL_GetError());
        return;
    }

    s.tap = MIX_LoadAudio(s.mixer, asset_path(kTapSoundFile).c_str(), true);
    if (!s.tap) {
        LOG_ERROR(g_log, "MIX_LoadAudio({}) failed: {}", kTapSoundFile, SDL_GetError());
    }

    s.music = MIX_LoadAudio(s.mixer, asset_path(kMusicFile).c_str(), true);
    if (!s.music) {
        LOG_ERROR(g_log, "MIX_LoadAudio({}) failed: {}", kMusicFile, SDL_GetError());
        return;
    }

    s.music_track = MIX_CreateTrack(s.mixer);
    if (!s.music_track || !MIX_SetTrackAudio(s.music_track, s.music)) {
        LOG_ERROR(g_log, "music track setup failed: {}", SDL_GetError());
        return;
    }
    MIX_SetTrackGain(s.music_track, s.cfg.music_gain);

    const SDL_PropertiesID options = SDL_CreateProperties();
    SDL_SetNumberProperty(options, MIX_PROP_PLAY_LOOPS_NUMBER, -1); // loop forever
    if (MIX_PlayTrack(s.music_track, options)) {
        LOG_INFO(g_log, "music: {} looping at gain {}", kMusicFile, s.cfg.music_gain);
    } else {
        LOG_ERROR(g_log, "MIX_PlayTrack failed: {}", SDL_GetError());
    }
    SDL_DestroyProperties(options);
}

void spawn_burst(AppState& s, float x, float y)
{
    ++s.taps;
    for (int i = 0; i < kBurstSize; ++i) {
        const float angle      = SDL_randf() * 2.0f * SDL_PI_F;
        const float speed      = 250.0f + SDL_randf() * 650.0f;
        const auto  [r, g, b]  = hue_to_rgb(SDL_randf());
        const Sparkle sparkle{x, y, std::cos(angle) * speed, std::sin(angle) * speed - 300.0f,
                              1.2f + SDL_randf() * 0.8f, r, g, b};

        // Fixed capacity, no allocation: when the container is full the particle is dropped.
        if (!s.sparkles.try_push_back(sparkle)) {
            ++s.dropped;
        }
    }

    if (s.mixer && s.tap) {
        MIX_PlayAudio(s.mixer, s.tap);
    }
    LOG_INFO(g_log, "tap #{} at ({:.0f}, {:.0f}): {} sparkles, {} dropped", s.taps, x, y, s.sparkles.size(),
             s.dropped);
    s.hud_dirty = true;
}

void rebuild_hud(AppState& s)
{
    s.hud_dirty = false;
    for (const TextLine& line : s.hud) {
        SDL_DestroyTexture(line.texture);
    }
    s.hud.clear();

    s.log_lines.clear();
    if (g_logging.hud) {
        s.log_seen = g_logging.hud->snapshot(s.log_lines);
    }
    if (!s.font) {
        return;
    }

    s.status.clear();
    s.status.push_back(stats_line(s));
    s.status.push_back(std::format("APNG: {} frames, {}x{}", s.frames.size(), s.anim_w, s.anim_h));
    s.status.push_back(std::format("sparkles: {}/{} (dropped {})", s.sparkles.size(), s.sparkles.capacity(), s.dropped));
    s.status.push_back(std::string{kInplaceVectorImpl});
    s.status.push_back(std::format("quill {}.{}.{}: {} lines logged, latest below", quill::VersionMajor,
                                   quill::VersionMinor, quill::VersionPatch, s.log_seen));
    s.status.push_back("tap the screen!");

    constexpr SDL_Color text_color{236, 240, 255, 255};
    constexpr SDL_Color log_color{150, 220, 170, 255};
    const std::size_t   first_log_line = kTitleLines.size() + s.status.size();
    const auto          as_view = [](const std::string& str) { return std::string_view{str}; };

    std::size_t index = 0;
    for (const std::string_view text : std::views::concat(kTitleLines, s.status | std::views::transform(as_view),
                                                          s.log_lines | std::views::transform(as_view))) {
        if (s.hud.size() == s.hud.capacity()) {
            break;
        }
        const SDL_Color color = index++ >= first_log_line ? log_color : text_color;
        if (text.empty()) {
            continue;
        }
        SDL_Surface* surface = TTF_RenderText_Blended(s.font, text.data(), text.size(), color);
        if (!surface) {
            continue;
        }
        if (SDL_Texture* texture = SDL_CreateTextureFromSurface(s.renderer, surface)) {
            s.hud.unchecked_push_back(TextLine{texture, static_cast<float>(surface->w), static_cast<float>(surface->h)});
        }
        SDL_DestroySurface(surface);
    }
}

void update(AppState& s, Uint64 now, float dt)
{
    ++s.fps_frames;
    if (now - s.fps_timer >= 500) {
        s.fps        = static_cast<int>(std::lround(s.fps_frames * 1000.0 / static_cast<double>(now - s.fps_timer)));
        s.fps_frames = 0;
        s.fps_timer  = now;
        s.hud_dirty  = true;
    }

    // quill's backend thread has written new lines: redraw the log panel.
    if (g_logging.hud && g_logging.hud->total() != s.log_seen) {
        s.hud_dirty = true;
    }

    if (!s.frames.empty() && now - s.frame_started >= s.frames[s.current_frame].delay_ms) {
        s.current_frame = (s.current_frame + 1) % s.frames.size();
        s.frame_started = now;
    }

    for (Sparkle& p : s.sparkles) {
        p.vy += 900.0f * dt;
        p.x += p.vx * dt;
        p.y += p.vy * dt;
        p.life -= dt;
    }
    std::erase_if(s.sparkles, [](const Sparkle& p) { return p.life <= 0.0f; });
}

void render(AppState& s, Uint64 now)
{
    SDL_Renderer* r = s.renderer;
    int w = 0;
    int h = 0;
    SDL_GetRenderOutputSize(r, &w, &h);
    const float t = static_cast<float>(now) / 1000.0f;

    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColorFloat(r, 0.05f + 0.03f * std::sin(t * 0.7f), 0.06f, 0.13f + 0.04f * std::sin(t * 0.5f), 1.0f);
    SDL_RenderClear(r);

    // APNG animation, centred and slowly rotating.
    if (!s.frames.empty()) {
        const float  size = static_cast<float>(std::min(w, h)) * 0.55f;
        const SDL_FRect dst{(static_cast<float>(w) - size) * 0.5f, (static_cast<float>(h) - size) * 0.5f, size, size};
        SDL_RenderTextureRotated(r, s.frames[s.current_frame].texture, nullptr, &dst, t * 20.0, nullptr, SDL_FLIP_NONE);
    }

    // Particles, additive blending.
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_ADD);
    for (const Sparkle& p : s.sparkles) {
        const float alpha = std::clamp(p.life, 0.0f, 1.0f);
        const float size  = 6.0f + 12.0f * alpha;
        SDL_SetRenderDrawColorFloat(r, p.r, p.g, p.b, alpha);
        const SDL_FRect rect{p.x - size * 0.5f, p.y - size * 0.5f, size, size};
        SDL_RenderFillRect(r, &rect);
    }
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);

    // HUD, kept inside the display's safe area (notches, rounded corners).
    SDL_Rect safe{0, 0, w, h};
    SDL_GetWindowSafeArea(s.window, &safe);
    const float density = SDL_GetWindowPixelDensity(s.window);
    const float margin  = 16.0f * (density > 0.0f ? density : 1.0f);
    const float x0      = static_cast<float>(safe.x) * density + margin;
    float       y       = static_cast<float>(safe.y) * density + margin;

    if (!s.hud.empty()) {
        float panel_w = 0.0f;
        float panel_h = 0.0f;
        for (const TextLine& line : s.hud) {
            panel_w = std::max(panel_w, line.w);
            panel_h += line.h * 1.1f;
        }
        const SDL_FRect panel{x0 - margin * 0.5f, y - margin * 0.5f, panel_w + margin, panel_h + margin};
        SDL_SetRenderDrawColorFloat(r, 0.0f, 0.0f, 0.0f, 0.45f);
        SDL_RenderFillRect(r, &panel);
    }
    for (const TextLine& line : s.hud) {
        const SDL_FRect dst{x0, y, line.w, line.h};
        SDL_RenderTexture(r, line.texture, nullptr, &dst);
        y += line.h * 1.1f;
    }

    SDL_RenderPresent(r);
}
} // namespace

// ---------------------------------------------------------------------------------------
// SDL3 main callbacks
// ---------------------------------------------------------------------------------------
SDL_AppResult SDL_AppInit(void** appstate, int, char**)
{
    SDL_SetAppMetadata("SDL3 C++26 Demo", "1.0", "com.example.sdl3demo");

    try {
        g_logging = demo::init_logging();
        g_log     = g_logging.logger;
    } catch (const std::exception& e) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "quill setup failed: %s", e.what());
        return SDL_APP_FAILURE;
    }
    LOG_INFO(g_log, "quill {}.{}.{} backend running", quill::VersionMajor, quill::VersionMinor, quill::VersionPatch);

    if (!init_libraries()) {
        return SDL_APP_FAILURE;
    }

    auto* s   = new AppState{};
    *appstate = s;
    log_config(s->cfg);

    if (!SDL_CreateWindowAndRenderer("SDL3 C++26 Demo", s->cfg.window_w, s->cfg.window_h,
                                     SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY, &s->window, &s->renderer)) {
        LOG_ERROR(g_log, "SDL_CreateWindowAndRenderer failed: {}", SDL_GetError());
        return SDL_APP_FAILURE;
    }
    SDL_SetRenderVSync(s->renderer, s->cfg.vsync ? 1 : 0);

    int out_w = 0;
    int out_h = 0;
    SDL_GetRenderOutputSize(s->renderer, &out_w, &out_h);

    load_animation(*s);
    load_font(*s, std::min(out_w, out_h));
    load_audio(*s);

    s->last_tick = s->fps_timer = SDL_GetTicks();
    return SDL_APP_CONTINUE;
}

SDL_AppResult SDL_AppIterate(void* appstate)
{
    auto&        s   = *static_cast<AppState*>(appstate);
    const Uint64 now = SDL_GetTicks();
    const float  dt  = std::min(0.1f, static_cast<float>(now - s.last_tick) / 1000.0f);
    s.last_tick      = now;

    update(s, now, dt);
    if (s.hud_dirty) {
        rebuild_hud(s);
    }
    render(s, now);
    return SDL_APP_CONTINUE;
}

SDL_AppResult SDL_AppEvent(void* appstate, SDL_Event* event)
{
    auto& s = *static_cast<AppState*>(appstate);
    switch (event->type) {
        case SDL_EVENT_QUIT:
            return SDL_APP_SUCCESS;

        case SDL_EVENT_KEY_DOWN:
            if (event->key.key == SDLK_AC_BACK || event->key.key == SDLK_ESCAPE) {
                return SDL_APP_SUCCESS;
            }
            break;

        case SDL_EVENT_FINGER_DOWN:
            SDL_ConvertEventToRenderCoordinates(s.renderer, event);
            spawn_burst(s, event->tfinger.x, event->tfinger.y);
            break;

        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            if (event->button.which != SDL_TOUCH_MOUSEID) { // touches are handled above
                SDL_ConvertEventToRenderCoordinates(s.renderer, event);
                spawn_burst(s, event->button.x, event->button.y);
            }
            break;

        default:
            break;
    }
    return SDL_APP_CONTINUE;
}

void SDL_AppQuit(void* appstate, SDL_AppResult)
{
    // The quill backend is left running: Android may run SDL_AppInit again in this process,
    // and quill's atexit handler flushes and stops it when the process exits.
    if (auto* s = static_cast<AppState*>(appstate)) {
        if (g_log) {
            LOG_INFO(g_log, "quit after {} taps", s->taps);
        }
        // One loop over two different containers.
        for (SDL_Texture* tex : std::views::concat(s->frames | std::views::transform(&Frame::texture),
                                                   s->hud | std::views::transform(&TextLine::texture))) {
            SDL_DestroyTexture(tex);
        }

        if (s->mixer) {
            MIX_DestroyMixer(s->mixer); // also destroys its tracks
        }
        if (s->tap) {
            MIX_DestroyAudio(s->tap);
        }
        if (s->music) {
            MIX_DestroyAudio(s->music);
        }
        if (s->font) {
            TTF_CloseFont(s->font);
        }
        if (s->renderer) {
            SDL_DestroyRenderer(s->renderer);
        }
        if (s->window) {
            SDL_DestroyWindow(s->window);
        }
        delete s;
    }
    quit_libraries();
}
