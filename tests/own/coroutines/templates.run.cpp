// Template coroutines ([temp.res], docs/design/coroutines.md D1.10): a function template, a
// member of a class template, a member template and a coroutine whose awaited operand depends
// on a template parameter are analysed again at each instantiation, with the promise type
// coroutine_traits gives for its signature. A coroutine in a template whose signature does not
// depend on a parameter is analysed in the definition too (#318).
// STDOUT-CHECKS: function-template-int function-template-char class-template-int
// STDOUT-CHECKS: class-template-long member-template awaited-in-template non-dependent-in-template
// STDOUT: repeat: 7 7 7
// STDOUT: repeat: x x
// STDOUT: box<int> counts 10 11 12
// STDOUT: box<long> counts 20 21
// STDOUT: member template pairs 1:2.5 3:4.5
// STDOUT: awaited 42 and 8
// STDOUT: fixed 3 3
#include <cstdio>

#include "generator.h"
#include "task.h"

template <class T>
Generator<T> repeat(T v, int n) {
  for (int i = 0; i < n; ++i) co_yield v;
}

template <class T>
struct Box {
  T base;
  Generator<T> counts(int n) const {
    for (int i = 0; i < n; ++i) co_yield base + T(i);
  }
  template <class U>
  Generator<T> pairs(U extra) const {
    co_yield base;
    co_yield T(extra * 2);
  }
};

template <class A>
Task wait(A a) {
  co_return co_await a;
}
struct Answer {
  int v;
  bool await_ready() { return true; }
  void await_suspend(std::coroutine_handle<>) {}
  int await_resume() { return v; }
};

template <int N>
Generator<int> fixed() {  // a signature without template parameters
  co_yield N;
  co_yield N;
}

template <class T>
void print(const char* what, Generator<T> g, const char* format) {
  std::printf("%s", what);
  while (g.next()) std::printf(format, g.value());
  std::printf("\n");
}

int main() {
  print("repeat:", repeat(7, 3), " %d");
  print("repeat:", repeat('x', 2), " %c");
  Box<int> bi{10};
  print("box<int> counts", bi.counts(3), " %d");
  Box<long> bl{20};
  print("box<long> counts", bl.counts(2), " %ld");
  Box<double> bd{1.0};
  Generator<double> g = bd.pairs(1.25);
  std::printf("member template pairs");
  for (const char* sep = " "; g.next(); sep = ":") std::printf("%s%g", sep, g.value());
  Box<double> bd3{3.0};
  Generator<double> g3 = bd3.pairs(2.25);
  for (const char* sep = " "; g3.next(); sep = ":") std::printf("%s%g", sep, g3.value());
  std::printf("\n");
  Task a = wait(Answer{42});
  a.h.resume();
  Task b = wait(Maybe{});
  b.h.resume();
  std::printf("awaited %d and %d\n", a.h.promise().value, b.h.promise().value);
  a.h.destroy();
  b.h.destroy();
  print("fixed", fixed<3>(), " %d");
}
