#pragma once

#include "lumina/core/log.hpp"

#include <cstdlib>

namespace lumina::core::detail {

/// Log a failed assertion with source location, then abort. Marked noreturn so
/// the compiler knows control does not continue past a failed LUM_ASSERT.
[[noreturn]] inline void assertFail(const char *expr, const char *msg,
                                    const char *file, int line) {
    logFormatted(LogLevel::Error, "assertion failed: ({}) at {}:{} — {}", expr,
                 file, line, msg);
    std::abort();
}

} // namespace lumina::core::detail

/// LUM_ASSERT(cond, msg): a checked invariant. In debug builds a false `cond`
/// logs and aborts; in release (NDEBUG) it compiles to nothing, so keep the
/// condition free of side effects. Use LUM_VERIFY when you need the check in
/// release too.
#ifdef NDEBUG
#define LUM_ASSERT(cond, msg) ((void)0)
#else
#define LUM_ASSERT(cond, msg)                                                  \
    do {                                                                       \
        if (!(cond)) {                                                         \
            ::lumina::core::detail::assertFail(#cond, (msg), __FILE__,         \
                                               __LINE__);                      \
        }                                                                      \
    } while (0)
#endif

/// LUM_VERIFY(cond, msg): like LUM_ASSERT but retained in release builds — for
/// invariants whose failure must never be silently ignored (e.g. a required
/// resource failed to initialise).
#define LUM_VERIFY(cond, msg)                                                  \
    do {                                                                       \
        if (!(cond)) {                                                         \
            ::lumina::core::detail::assertFail(#cond, (msg), __FILE__,         \
                                               __LINE__);                      \
        }                                                                      \
    } while (0)

/// Marks a code path the programmer believes is unreachable.
#define LUM_UNREACHABLE(msg)                                                   \
    ::lumina::core::detail::assertFail("unreachable", (msg), __FILE__, __LINE__)
