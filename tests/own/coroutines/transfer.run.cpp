// The three forms of await_suspend ([expr.await]/5.1): void suspends; bool suspends on true and
// resumes at once on false; a coroutine_handle suspends and resumes that coroutine as a tail call
// (symmetric transfer, #318). transfer-chain.run.cpp runs a million transfers.
// STDOUT: bool false went on: 1
// STDOUT: ready 7, maybe 8, transfer 9
// STDOUT: suspended at the void awaiter
// STDOUT: done 1, value 7
#include <coroutine>
#include <cstdio>

#include "task.h"

struct Suspend {
  bool await_ready() { return false; }
  void await_suspend(std::coroutine_handle<>) {}
  void await_resume() {}
};

int trace = 0;
Task forms() {
  int a = co_await Ready{};
  long b = co_await Maybe{};  // await_suspend returns false: no suspension
  trace = 1;
  int& c = co_await Transfer{};  // to std::noop_coroutine(), which returns to the resumer
  std::printf("ready %d, maybe %ld, transfer %d\n", a, b, c);
  co_await Suspend{};
  co_return a;
}

int main() {
  Task t = forms();
  t.h.resume();  // to the transfer, which returns here through the no-op coroutine
  std::printf("bool false went on: %d\n", trace);
  t.h.resume();
  std::printf("suspended at the void awaiter\n");
  t.h.resume();
  std::printf("done %d, value %d\n", int(t.h.done()), t.h.promise().value);
  t.h.destroy();
}
