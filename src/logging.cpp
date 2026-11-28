#include "logging.hpp"

#include <SDL3/SDL.h>

#include "quill/Backend.h"
#include "quill/Frontend.h"
#include "quill/core/PatternFormatterOptions.h"

#if defined(SDL_PLATFORM_ANDROID)
#include "quill/sinks/AndroidSink.h"
#else
#include "quill/sinks/ConsoleSink.h"
#endif

namespace demo
{
namespace
{
constexpr std::size_t kMaxLineLength = 72;
}

void HudLogSink::write_log(quill::MacroMetadata const*, std::uint64_t, std::string_view, std::string_view,
                           std::string const&, std::string_view, quill::LogLevel, std::string_view,
                           std::string_view, std::vector<std::pair<std::string, std::string>> const*,
                           std::string_view, std::string_view log_statement)
{
    // log_statement is the line formatted with the logger's pattern, ending in '\n'.
    while (!log_statement.empty() && (log_statement.back() == '\n' || log_statement.back() == '\r')) {
        log_statement.remove_suffix(1);
    }
    std::string line{log_statement.substr(0, kMaxLineLength)};
    if (log_statement.size() > kMaxLineLength) {
        line += "...";
    }

    const std::lock_guard lock{m_mutex};
    if (m_lines.size() == m_lines.capacity()) {
        m_lines.erase(m_lines.begin()); // drop the oldest line
    }
    m_lines.unchecked_push_back(std::move(line));
    m_total.fetch_add(1, std::memory_order_relaxed);
}

std::uint64_t HudLogSink::snapshot(LogLines& out) const
{
    const std::lock_guard lock{m_mutex};
    out = m_lines;
    return m_total.load(std::memory_order_relaxed);
}

Logging init_logging()
{
    quill::BackendOptions options;
    // On POSIX the duplicate-backend check uses a lock file under /tmp, which Android apps
    // don't have. This app has a single backend, so the check isn't needed.
    options.check_backend_singleton_instance = false;
    // The default notifier writes to stderr, which goes nowhere on Android.
    options.error_notifier = [](std::string const& message) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "quill: %s", message.c_str());
    };
    quill::Backend::start(options); // std::call_once inside: later calls are no-ops

#if defined(SDL_PLATFORM_ANDROID)
    quill::AndroidSinkConfig android_config;
    android_config.set_tag("sdl3demo");
    android_config.set_format_message(false); // logcat adds its own timestamp and level
    std::shared_ptr<quill::Sink> platform_sink =
        quill::Frontend::create_or_get_sink<quill::AndroidSink>("logcat", android_config);
#else
    std::shared_ptr<quill::Sink> platform_sink = quill::Frontend::create_or_get_sink<quill::ConsoleSink>("console");
#endif
    std::shared_ptr<quill::Sink> hud_sink = quill::Frontend::create_or_get_sink<HudLogSink>("hud");

    // quill's README recommends the system clock on Android.
    quill::Logger* logger = quill::Frontend::create_or_get_logger(
        "app", std::vector<std::shared_ptr<quill::Sink>>{platform_sink, hud_sink},
        quill::PatternFormatterOptions{"%(time) %(log_level_short_code) %(message)", "%H:%M:%S"},
        quill::ClockSourceType::System);

    return Logging{logger, std::static_pointer_cast<HudLogSink>(hud_sink)};
}
} // namespace demo
