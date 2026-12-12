// ycxx.org/try: YCXX Policies, effect bounds. `with_tax` is declared pure (no effects), but it
// writes to the log. ycxx rejects the call when it checks the program. GCC builds it and it runs
// without complaint: nothing at run time can see this rule.
//   ycxx cxx -fcheck-policies -fsyntax-only -I/opt/ycxx/include pure.cpp
//   g++ -std=c++26 -I/opt/ycxx/include pure.cpp -o pure && ./pure
// Fix it: log in `main` instead, or declare `with_tax` with the Logs bound.
// expect-policy-error: 'log_line' may use effect 'Log'
// expect-run: output log: 200
// try-targets: host
// try-flags: -I/opt/ycxx/include
// try-actions: policy run compile syntax
#include <cstdio>
#include <ycxx/effects.hpp>

namespace fx = ycxx::effects;

struct Log;                // an effect: writing to the log
using Pure = fx::set<>;    // no effects at all
using Logs = fx::set<Log>;

void log_line(int value) noexcept { std::printf("log: %d\n", value); }

int tax(int cents) noexcept { return cents / 5; }

int with_tax(int cents) noexcept {
  const int t = tax(cents);
  log_line(t);  // the bug: a pure function with a side effect
  return cents + t;
}

// The policy: log_line is trusted to log; tax and with_tax are verified to be pure.
using Rules = fx::use_policy<fx::trusted<decltype(&log_line), &log_line, Logs>,
                             fx::bound<decltype(&tax), &tax, Pure>,
                             fx::bound<decltype(&with_tax), &with_tax, Pure>>;

int main() {
  std::printf("1000 cents with tax: %d\n", with_tax(1000));
  return 0;
}
