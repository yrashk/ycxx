// A coroutine lambda outside any function body ([expr.prim.lambda.closure], [dcl.fct.def.coroutine]):
// at namespace scope, as a static inline data member's initializer, in a default member
// initializer, as the operand of decltype, and as a static block variable's initializer, where its
// own awaits are not the initializer's ([expr.await]/2). Its body is a function body wherever it
// appears (#318).
// STDOUT-CHECKS: namespace-scope static-member default-member-initializer decltype-operand
// STDOUT-CHECKS: static-local static-local-yield static-local-in-lambda
// STDOUT: namespace scope: 0 1 2
// STDOUT: static member: 5
// STDOUT: default member initializer: 6
// STDOUT: decltype operand: 4
// STDOUT: static local: 3
// STDOUT: static local yield: 6
// STDOUT: static local in a lambda: 9
#include <cstdio>

#include "generator.h"
#include "task.h"

auto gen = [](int n) -> Generator<int> {
  for (int i = 0; i < n; ++i) co_yield i;
};

struct C {
  static inline auto m = []() -> Task { co_return 5; };
  decltype([]() -> Task { co_return 6; }) d = {};
};

using Four = decltype([]() -> Task {
  co_return co_await Ready{} - 3;
});

int finish(Task t) {
  t.h.resume();
  const int value = t.h.promise().value;
  t.h.destroy();
  return value;
}

int static_local() {
  static auto l = []() -> Task { co_return 3; };
  return finish(l());
}
int static_local_yield() {
  static auto g = [](int n) -> Generator<int> { co_yield n * 2; };
  Generator<int> six = g(3);
  return six.next() ? six.value() : 0;
}
auto in_lambda = []() -> int {
  static auto l = []() -> Task { co_return 9; };
  return finish(l());
};

int main() {
  std::printf("namespace scope:");
  Generator<int> g = gen(3);
  while (g.next()) std::printf(" %d", g.value());
  std::printf("\n");
  std::printf("static member: %d\n", finish(C::m()));
  C c;
  std::printf("default member initializer: %d\n", finish(c.d()));
  std::printf("decltype operand: %d\n", finish(Four{}()));
  std::printf("static local: %d\n", static_local());
  std::printf("static local yield: %d\n", static_local_yield());
  std::printf("static local in a lambda: %d\n", in_lambda());
}
