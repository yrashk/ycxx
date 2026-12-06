// CHECKS: builtin-addresses stack-growth-direction frame-record-layout distinct-return-addresses
#include "../coverage-checks.h"
// GNU `__builtin_return_address(n)` and `__builtin_frame_address(n)` (docs/EXTENSIONS.md, #2097):
// level 0 is the calling function's frame record, holding the caller's frame record and the
// return address (System V AMD64 ABI §3.2.2, AAPCS64 §6.4.6). GCC and Clang give the same
// answers at -O0 and -O2. Level 1 is in frame-address-level-one.run.cpp.
using address = void*;

[[gnu::noinline]] address here() { return __builtin_return_address(0); }
[[gnu::noinline]] address frame() { return __builtin_frame_address(0); }

// The frame record at level 0 holds the caller's frame address and this call's return address.
[[gnu::noinline]] int record(address caller) {
  auto words = static_cast<address*>(__builtin_frame_address(0));
  return (words[0] == caller) + 2 * (words[1] == __builtin_return_address(0));
}

constexpr unsigned level = 0;

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  if (checks.fail_if("builtin-addresses", (!here() || !frame()) ? true : false))
    return 1;
  // A callee's frame lies below its caller's: the stack grows down on both targets.
  const address mine = __builtin_frame_address(level);
  checks.fail_if("stack-growth-direction", (!(static_cast<char*>(frame()) < static_cast<char*>(mine))) ? true : false);
  checks.fail_if("frame-record-layout", (record(mine) != 3) ? true : false);
  // Two calls from one function return to different places. The calls go through a volatile
  // pointer, as GCC 16 at -O2 takes `here` for a const function and merges direct calls.
  address (*volatile call)() = here;
  const address first = call();
  const address second = call();
  checks.fail_if("distinct-return-addresses", (first == second) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
