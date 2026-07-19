#pragma once

#include <format>
#include <string_view>
#include <utility>

namespace lumina::core {

enum class LogLevel { Trace, Info, Warn, Error };

/// Compile-time minimum level. Calls below it are stripped by the macros with
/// no runtime cost. Overridable from the build (e.g. -DLUMINA_MIN_LOG_LEVEL=1).
#ifndef LUMINA_MIN_LOG_LEVEL
#ifdef NDEBUG
#define LUMINA_MIN_LOG_LEVEL 1 // Info in release
#else
#define LUMINA_MIN_LOG_LEVEL 0 // Trace in debug
#endif
#endif

/// The one sink. This is a *stateless* free function, not a logger object with
/// mutable global state — so it is consistent with Lumina's "no singletons"
/// invariant. It writes preformatted text; formatting happens in the macros so
/// the variadic std::format lives at the call site (better diagnostics).
void logMessage(LogLevel level, std::string_view message);

/// Format-and-log helper used by the macros. Kept in the header (templated on
/// the argument pack) so std::format's compile-time checking applies per call.
template <typename... Args>
void logFormatted(LogLevel level, std::format_string<Args...> fmt,
                  Args &&...args) {
    logMessage(level, std::format(fmt, std::forward<Args>(args)...));
}

} // namespace lumina::core

// ----------------------------------------------------------------------------
// Macros: they gate on the compile-time level so disabled levels vanish, and
// they route through logFormatted so callers write LUM_LOG_INFO("x={}", x).
// ----------------------------------------------------------------------------
#define LUM_LOG_IMPL(lvl, ...) ::lumina::core::logFormatted((lvl), __VA_ARGS__)

#if LUMINA_MIN_LOG_LEVEL <= 0
#define LUM_LOG_TRACE(...)                                                     \
    LUM_LOG_IMPL(::lumina::core::LogLevel::Trace, __VA_ARGS__)
#else
#define LUM_LOG_TRACE(...) ((void)0)
#endif

#if LUMINA_MIN_LOG_LEVEL <= 1
#define LUM_LOG_INFO(...)                                                      \
    LUM_LOG_IMPL(::lumina::core::LogLevel::Info, __VA_ARGS__)
#else
#define LUM_LOG_INFO(...) ((void)0)
#endif

#if LUMINA_MIN_LOG_LEVEL <= 2
#define LUM_LOG_WARN(...)                                                      \
    LUM_LOG_IMPL(::lumina::core::LogLevel::Warn, __VA_ARGS__)
#else
#define LUM_LOG_WARN(...) ((void)0)
#endif

#if LUMINA_MIN_LOG_LEVEL <= 3
#define LUM_LOG_ERROR(...)                                                     \
    LUM_LOG_IMPL(::lumina::core::LogLevel::Error, __VA_ARGS__)
#else
#define LUM_LOG_ERROR(...) ((void)0)
#endif
