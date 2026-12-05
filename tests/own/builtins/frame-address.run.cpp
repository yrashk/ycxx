// GNU `__builtin_return_address(n)` and `__builtin_frame_address(n)` (docs/EXTENSIONS.md, #2097):
// level 0 is the calling function's frame record, holding the caller's frame record and the
// return address (System V AMD64 ABI §3.2.2, AAPCS64 §6.4.6); a level n follows n saved frame
// pointers. GCC and Clang give the same answers at -O0 and -O2.
using address = void*;

[[gnu::noinline]] address here() { return __builtin_return_address(0); }
[[gnu::noinline]] address frame() { return __builtin_frame_address(0); }
[[gnu::noinline]] address caller_frame() { return __builtin_frame_address(1); }
[[gnu::noinline]] address caller_return() { return __builtin_return_address(1); }

// The frame record at level 0 holds the caller's frame address and this call's return address.
[[gnu::noinline]] int record(address caller) {
  auto words = static_cast<address*>(__builtin_frame_address(0));
  return (words[0] == caller) + 2 * (words[1] == __builtin_return_address(0));
}

// Level 1 from a callee is this frame's own level 0, and its return address is this call's.
[[gnu::noinline]] int levels() {
  const address mine = __builtin_frame_address(0);
  const address mine_returns_to = __builtin_return_address(0);
  const address seen = caller_frame();
  const address seen_return = caller_return();
  return (seen == mine) + 2 * (seen_return == mine_returns_to);
}

constexpr unsigned level = 0;

int main() {
  if (!here() || !frame()) return 1;
  // A callee's frame lies below its caller's: the stack grows down on both targets.
  const address mine = __builtin_frame_address(level);
  if (!(static_cast<char*>(frame()) < static_cast<char*>(mine))) return 2;
  if (record(mine) != 3) return 3;
  if (levels() != 3) return 4;
  // Two calls from one function return to different places. The calls go through a volatile
  // pointer, as GCC 16 at -O2 takes `here` for a const function and merges direct calls.
  address (*volatile call)() = here;
  const address first = call();
  const address second = call();
  if (first == second) return 5;
  return 0;
}
