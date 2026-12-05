// `__builtin_frame_address(1)` and `__builtin_return_address(1)` from a callee are its caller's
// level 0: a level n follows n saved frame pointers (AAPCS64 §6.4.6, System V AMD64 ABI §3.2.2;
// docs/EXTENSIONS.md, #2097). GCC documents a nonzero level's value as unspecified on some targets.
// XFAIL: gcc@darwin-arm64 GCC 16 on Darwin gives other level-1 answers (#2661)
using address = void*;

[[gnu::noinline]] address caller_frame() { return __builtin_frame_address(1); }
[[gnu::noinline]] address caller_return() { return __builtin_return_address(1); }

// Level 1 from a callee is this frame's own level 0, and its return address is this call's.
[[gnu::noinline]] int levels() {
  const address mine = __builtin_frame_address(0);
  const address mine_returns_to = __builtin_return_address(0);
  const address seen = caller_frame();
  const address seen_return = caller_return();
  return (seen == mine) + 2 * (seen_return == mine_returns_to);
}

int main() { return levels() == 3 ? 0 : 1; }
