// STDOUT-CHECKS: wide-promise-address peer-frame-release
// libycxx's std::coroutine_handle, compiled by the compiler under test, finds the promise of a
// Clang-compiled coroutine frame (handle-peer-frames.cpp) when the promise is aligned to 32: at
// twice the pointer size rounded up to 32 ([coroutine.handle], [dcl.fct.def.coroutine], #318).
// XFAIL: ycxx class alignment greater than 16 bytes (#303)
// PEER: handle-peer-frames.cpp
// STDOUT: wide promise at 32, from_promise 1, value 0
// STDOUT: wide finished: freed 1
#include <coroutine>
#include <cstdio>

extern "C" void* peer_wide(int v);
extern "C" int peer_frames_freed;

struct alignas(32) WidePromise {
  int value;
};

int main() {
  // The promise sits at 32; the coroutine's final suspend does not suspend, so
  // finishing frees the frame.
  auto w = std::coroutine_handle<WidePromise>::from_address(peer_wide(41));
  WidePromise& wp = w.promise();
  std::printf("wide promise at %d, from_promise %d, value %d\n",
              int(reinterpret_cast<char*>(&wp) - static_cast<char*>(w.address())),
              int(std::coroutine_handle<WidePromise>::from_promise(wp).address() == w.address()), wp.value);
  w.resume();
  std::printf("wide finished: freed %d\n", peer_frames_freed);
  return 0;
}
