// STDOUT-CHECKS: ordinary-promise-alignment*5 over-aligned-promise-offsets*3
// __builtin_coro_promise moves between a frame and its promise by the frame header's size (two
// pointers) rounded up to the promise's alignment, and back ([coroutine.handle.promise], #318).
// STDOUT: align 1: 16 back 1
// STDOUT: align 2: 16 back 1
// STDOUT: align 4: 16 back 1
// STDOUT: align 8: 16 back 1
// STDOUT: align 16: 16 back 1
// STDOUT: align 32: 32 back 1
// STDOUT: align 64: 64 back 1
// STDOUT: align 128: 128 back 1
#include <cstdio>

char frame[512];  // the builtin only adds or subtracts the offset

template <unsigned long A> void show() {
  void* promise = __builtin_coro_promise(frame, A, false);
  void* back = __builtin_coro_promise(promise, A, true);
  std::printf("align %lu: %d back %d\n", A, int(static_cast<char*>(promise) - frame), int(back == frame));
}

int main() {
  show<1>();
  show<2>();
  show<4>();
  show<8>();
  show<16>();
  show<32>();
  show<64>();
  show<128>();
}
