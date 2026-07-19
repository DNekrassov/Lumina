#include "lumina/core/log.hpp"

#include <cstdio>

namespace lumina::core {

namespace {

const char *levelTag(LogLevel level) {
    switch (level) {
    case LogLevel::Trace:
        return "TRACE";
    case LogLevel::Info:
        return "INFO ";
    case LogLevel::Warn:
        return "WARN ";
    case LogLevel::Error:
        return "ERROR";
    }
    return "UNKOWN LOG LEVEL ";
}

} // namespace

void logMessage(LogLevel level, std::string_view message) {
    // Honour the compile-time minimum level here too, not just in the macros.
    // Callers that pick a level at runtime (e.g. the GL debug callback maps a GL
    // severity to a LogLevel) reach the sink directly, bypassing the macro
    // gating — this makes the threshold consistent for them. It stays a
    // compile-time constant, so there is no mutable global logger state.
    if (static_cast<int>(level) < LUMINA_MIN_LOG_LEVEL) {
        return;
    }

    // Everything to stderr for now: unbuffered enough for interleaving with a
    // running frame loop, and keeps stdout clean. A richer sink (colour, file,
    // ImGui console) can replace this body without touching call sites.
    std::fprintf(stderr, "[%s] %.*s\n", levelTag(level),
                 static_cast<int>(message.size()), message.data());
}

} // namespace lumina::core
