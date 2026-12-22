#pragma once

/// @file
/// Always-on precondition checks (CPLOTPLOT_ASSERT).

namespace cplotplot::detail {

/// Report a failed assertion and terminate the process.
///
/// Prints `<file>:<line>: CPlotPlot assertion failed: <expr>: <message>` to
/// stderr, flushes it and calls std::abort(). Never returns and never
/// throws. Use it only through CPLOTPLOT_ASSERT.
///
/// @param expr    Stringified condition that evaluated to false.
/// @param message Human-readable description of the violated precondition.
/// @param file    Source file of the failed check (__FILE__).
/// @param line    Source line of the failed check (__LINE__).
[[noreturn]] void assert_fail(const char* expr, const char* message,
                              const char* file, int line) noexcept;

}  // namespace cplotplot::detail

/// Check a precondition whose violation is a programming error.
///
/// Active in every build type (Debug and Release), so a violation is
/// never silent: on failure it prints file:line, the condition and
/// @p message to stderr and calls std::abort(). It is an expression of
/// type void, so it can be used in constexpr functions; a failure during
/// constant evaluation is a compile error.
///
/// Do not use it to validate user input; those failures
/// are reported through Expected.
///
/// @param cond    Condition that must hold.
/// @param message String literal describing the precondition.
#define CPLOTPLOT_ASSERT(cond, message)                                     \
    (static_cast<bool>(cond)                                             \
         ? static_cast<void>(0)                                          \
         : ::cplotplot::detail::assert_fail(#cond, message, __FILE__, __LINE__))
