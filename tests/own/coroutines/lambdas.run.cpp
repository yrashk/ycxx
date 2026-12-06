// Coroutine lambdas ([expr.prim.lambda.closure], [dcl.fct.def.coroutine]/3-4): captures are
// members of the closure, which must outlive the coroutine, and parameters are copied into the
// frame. Generic lambdas are coroutines per specialization (D1.10), and a lambda in a function
// template per instantiation. lambda-promise.run.cpp covers the closure as the promise's
// first argument (#318).
// STDOUT-CHECKS: captureless captures mutable static generic-int generic-double explicit-template
// STDOUT-CHECKS: in-a-template
// STDOUT: captureless: 1 2 3
// STDOUT: captures: base 100, step 5: 100 105 110
// STDOUT: mutable: 1 2 3, calls 1
// STDOUT: static: 9
// STDOUT: generic int: 4 5
// STDOUT: generic double: 0.5 1.5
// STDOUT: explicit template: 3 3 3
// STDOUT: in a template: 6 7
#include <cstdio>

#include "generator.h"
#include "task.h"

template <class T>
void print(const char* what, Generator<T> g, const char* format) {
  std::printf("%s:", what);
  while (g.next()) std::printf(format, g.value());
  std::printf("\n");
}

// The closure outlives the coroutine: it is alive until print returns.
template <class T>
void shifted(T base) {
  auto by = [base](int n) -> Generator<T> {
    for (int i = 0; i < n; ++i) co_yield base + T(i);
  };
  print("in a template", by(2), " %d");
}

int main() {
  auto count = []() -> Generator<int> {
    co_yield 1;
    co_yield 2;
    co_yield 3;
  };
  print("captureless", count(), " %d");

  int base = 100, step = 5;
  auto stepped = [base, &step](int n) -> Generator<int> {
    for (int i = 0; i < n; ++i) co_yield base + i * step;
  };
  std::printf("captures: base %d, step %d", base, step);
  print("", stepped(3), " %d");

  int calls = 0;
  auto counter = [next = 1, &calls]() mutable -> Generator<int> {
    ++calls;
    while (next <= 3) co_yield next++;
  };
  {
    Generator<int> g = counter();
    std::printf("mutable:");
    for (const char* sep = " "; g.next(); sep = " ") std::printf("%s%d", sep, g.value());
    std::printf(", calls %d\n", calls);
  }

  auto nine = []() static -> Task { co_return 9; };
  Task t = nine();
  t.h.resume();
  std::printf("static: %d\n", t.h.promise().value);
  t.h.destroy();

  auto twice = [](auto x) -> Generator<decltype(x)> {
    co_yield x;
    co_yield x + 1;
  };
  print("generic int", twice(4), " %d");
  print("generic double", twice(0.5), " %g");

  auto thrice = []<class T>(T v) -> Generator<T> {
    for (int i = 0; i < 3; ++i) co_yield v;
  };
  print("explicit template", thrice(3), " %d");

  shifted(6);
}
