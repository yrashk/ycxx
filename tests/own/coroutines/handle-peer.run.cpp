// STDOUT-CHECKS: initial-peer-state repeated-peer-resumption*3 peer-completion peer-destruction promise-recovery erased-handle-destruction
// libycxx's std::coroutine_handle, compiled by the compiler under test, drives coroutine frames
// that the oracle Clang laid out (handle-peer-frames.cpp): done(), resume(), destroy(),
// promise() and from_promise() read the frame header both compilers share
// ([coroutine.handle], [dcl.fct.def.coroutine], #318): the resume and destroy functions first,
// then the promise at the header's size rounded up to the promise's alignment.
// handle-peer-wide.run.cpp covers a promise aligned beyond the header.
// PEER: handle-peer-frames.cpp
// STDOUT: initially done 0, value 0
// STDOUT: value 10 after 1 yields
// STDOUT: value 20 after 2 yields
// STDOUT: value 30 after 3 yields
// STDOUT: finished: done 1, locals destroyed 1, freed 0
// STDOUT: destroyed: freed 1
// STDOUT: from_promise 1, promise at 16
// STDOUT: mid destroy: locals destroyed 2, freed 2
#include <coroutine>
#include <cstdio>

extern "C" void* peer_counter(int limit);
extern "C" int peer_locals_destroyed;
extern "C" int peer_frames_freed;

// The peers' promises, as far as the test reads them: same members, same alignment.
struct CounterPromise {
  int value;
  int yields;
};

int main() {
  auto h = std::coroutine_handle<CounterPromise>::from_address(peer_counter(3));
  std::printf("initially done %d, value %d\n", int(h.done()), h.promise().value);
  for (;;) {
    h.resume();
    if (h.done()) break;
    std::printf("value %d after %d yields\n", h.promise().value, h.promise().yields);
  }
  std::printf("finished: done %d, locals destroyed %d, freed %d\n", int(h.done()), peer_locals_destroyed,
              peer_frames_freed);
  h.destroy();
  std::printf("destroyed: freed %d\n", peer_frames_freed);

  // A coroutine destroyed at a yield destroys its local, then frees its frame.
  auto g = std::coroutine_handle<CounterPromise>::from_address(peer_counter(5));
  g.resume();
  CounterPromise& p = g.promise();
  std::printf("from_promise %d, promise at %d\n",
              int(std::coroutine_handle<CounterPromise>::from_promise(p) == g),
              int(reinterpret_cast<char*>(&p) - static_cast<char*>(g.address())));
  std::coroutine_handle<> erased = g;
  erased.destroy();
  std::printf("mid destroy: locals destroyed %d, freed %d\n", peer_locals_destroyed, peer_frames_freed);
  return 0;
}
