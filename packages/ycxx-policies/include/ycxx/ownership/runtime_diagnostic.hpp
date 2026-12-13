#pragma once

// The standalone package reports failures without depending on the YCXX compiler's renderer.
// Hosted applications opt into stderr. The default guard path stays usable on bare targets.
#if (YCXX_POLICIES_HOSTED_DIAGNOSTICS) == 1
#include <cstdio>
#include <cstdlib>
#include <cstring>
#if defined(__unix__) || defined(__APPLE__)
#include <cerrno>
#include <signal.h>
#include <unistd.h>
#endif
#endif

namespace ycxx::ownership::detail {

enum class guard_violation {
  observe_spent, consume_spent, live_linear, budget_exhausted, scope_mismatch, inactive_variant, empty_variant,
};

#if (YCXX_POLICIES_HOSTED_DIAGNOSTICS) == 1
inline bool diagnostics_color() noexcept {
#if defined(__unix__) || defined(__APPLE__)
  const char* no_color = std::getenv("NO_COLOR");
  const char* term = std::getenv("TERM");
  return ::isatty(STDERR_FILENO) && (!no_color || !*no_color) && (!term || std::strcmp(term, "dumb") != 0);
#else
  return false;
#endif
}

inline void report_guard_violation(guard_violation reason, unsigned long long expected,
                                   unsigned long long actual) noexcept {
  const bool colors = diagnostics_color();
  const char* error = colors ? "\x1b[1;31merror\x1b[0m" : "error";
  const char* note = colors ? "\x1b[1;36mnote\x1b[0m" : "note";
  const char* help = colors ? "\x1b[1;32mhelp\x1b[0m" : "help";
  const char* headline = "";
  const char* detail = "";
  const char* advice = "";
  char context[144];
  switch (reason) {
    case guard_violation::observe_spent:
      headline = "cannot observe a resource that is no longer live";
      detail = "the resource was moved or consumed";
      advice = "observe the resource before consuming it, or use its new owner after a move";
      break;
    case guard_violation::consume_spent:
      headline = "cannot consume or transfer a resource that is no longer live";
      detail = "a previous move or consumption made this state unavailable";
      advice = "consume the resource only once and use its new owner after a move";
      break;
    case guard_violation::live_linear:
      headline = "a live linear resource reached the end of its scope";
      detail = "a linear resource must be consumed exactly once";
      advice = "consume the resource or transfer it to another owner on every path out of the scope";
      break;
    case guard_violation::budget_exhausted:
      headline = "effect budget exhausted before the next use";
      std::snprintf(context, sizeof(context), "this budget allows at most %llu %s", expected, expected == 1 ? "use" : "uses");
      detail = context;
      advice = "reduce the number of calls that spend this budget, or raise the limit if the contract permits it";
      break;
    case guard_violation::scope_mismatch:
      headline = "capability scope does not match the requested resource";
      std::snprintf(context, sizeof(context), "the token was granted for scope %llu and the operation requested scope %llu",
                    expected, actual);
      detail = context;
      advice = "use a capability granted for the requested scope";
      break;
    case guard_violation::inactive_variant:
      headline = "cannot access an inactive variant alternative";
      std::snprintf(context, sizeof(context), "the operation requested the %s alternative and the %s alternative is active",
                    expected ? "second" : "first", actual ? "second" : "first");
      detail = context;
      advice = "check holds_first() or holds_second() before accessing or taking an alternative";
      break;
    case guard_violation::empty_variant:
      headline = "cannot access a variant after its active value was taken";
      advice = "use the value returned by take_first() or take_second()";
      break;
  }
  char message[512];
  const int length = *detail
      ? std::snprintf(message, sizeof(message), "ycxx policies: %s: %s\n%s: %s\n%s: %s\n", error, headline, note, detail, help, advice)
      : std::snprintf(message, sizeof(message), "ycxx policies: %s: %s\n%s: %s\n", error, headline, help, advice);
  if (length <= 0) return;
  auto count = static_cast<decltype(sizeof(message))>(length);
  if (count >= sizeof(message)) count = sizeof(message) - 1;
#if defined(__unix__) || defined(__APPLE__)
  // Termination must not depend on the orientation or lock of the C stderr stream.
  // Leave SIGPIPE blocked on this thread until the immediately following guard trap.
  sigset_t blocked;
  // Darwin provides the signal-set operations as function-like macros.
  if (sigemptyset(&blocked) != 0 || sigaddset(&blocked, SIGPIPE) != 0 ||
      ::pthread_sigmask(SIG_BLOCK, &blocked, nullptr) != 0) return;
  const char* cursor = message;
  while (count) {
    const auto written = ::write(STDERR_FILENO, cursor, count);
    if (written < 0 && errno == EINTR) continue;
    if (written <= 0) break;
    cursor += written;
    count -= static_cast<decltype(count)>(written);
  }
#else
  std::fwrite(message, 1, count, stderr);
  std::fflush(stderr);
#endif
}
#endif

}  // namespace ycxx::ownership::detail
