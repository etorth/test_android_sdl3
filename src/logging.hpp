// quill logging for the demo.
//
// The app logger writes to two sinks:
//   * quill::AndroidSink (logcat, tag "sdl3demo") on Android, quill::ConsoleSink on desktop
//   * demo::HudLogSink, which keeps the last few formatted lines so the HUD can show them
//
// quill formats and writes on its own backend thread; LOG_INFO(...) on the app thread only
// copies the arguments into a per-thread queue.
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "quill/LogMacros.h"
#include "quill/Logger.h"
#include "quill/sinks/Sink.h"

#include "compat/inplace_vector.hpp"

namespace demo
{
inline constexpr std::size_t kLogLines = 6;
using LogLines                         = std::inplace_vector<std::string, kLogLines>;

// write_log() runs on quill's backend thread; snapshot()/total() are called from the app
// thread.
class HudLogSink final : public quill::Sink
{
public:
    void write_log(quill::MacroMetadata const* log_metadata, std::uint64_t log_timestamp,
                   std::string_view thread_id, std::string_view thread_name, std::string const& process_id,
                   std::string_view logger_name, quill::LogLevel log_level,
                   std::string_view log_level_description, std::string_view log_level_short_code,
                   std::vector<std::pair<std::string, std::string>> const* named_args,
                   std::string_view log_message, std::string_view log_statement) override;

    void flush_sink() noexcept override {}

    // Copies the buffered lines into `out` and returns the number of lines written so far.
    std::uint64_t snapshot(LogLines& out) const;

    std::uint64_t total() const noexcept { return m_total.load(std::memory_order_relaxed); }

private:
    mutable std::mutex         m_mutex;
    LogLines                   m_lines;
    std::atomic<std::uint64_t> m_total{0};
};

struct Logging
{
    quill::Logger*              logger = nullptr;
    std::shared_ptr<HudLogSink> hud;
};

// Starts the quill backend thread (once per process) and creates or reuses the "app" logger.
// Safe to call again: Android can run SDL's main more than once in the same process. Throws
// on failure.
Logging init_logging();
} // namespace demo
