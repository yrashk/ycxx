// STDOUT-CHECKS: bool-false-continuation ready-awaiter-value bool-awaiter-value transfer-awaiter-value
// STDOUT-CHECKS: void-awaiter-suspension final-suspension return-value
// The three forms of await_suspend ([expr.await]/5.1): void suspends; bool suspends on true and
// resumes at once on false; a coroutine_handle suspends and resumes that coroutine as a tail call
// (symmetric transfer, #318). transfer-chain.run.cpp runs a million transfers.
// STDOUT: bool false went on: 1
// STDOUT: ready 7
// STDOUT: maybe 8
// STDOUT: transfer 9
// STDOUT: suspended at the void awaiter: 1
// STDOUT: done 1
// STDOUT: value 7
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
  std::printf("ready %d\nmaybe %ld\ntransfer %d\n", a, b, c);
  co_await Suspend{};
  co_return a;
}

int main() {
  Task t = forms();
  t.h.resume();  // to the transfer, which returns here through the no-op coroutine
  std::printf("bool false went on: %d\n", trace);
  t.h.resume();
  const bool suspended = !t.h.done();
  std::printf("suspended at the void awaiter: %d\n", int(suspended));
  if (!suspended) {
    t.h.destroy();
    return 1;
  }
  t.h.resume();
  std::printf("done %d\nvalue %d\n", int(t.h.done()), t.h.promise().value);
  t.h.destroy();
}
