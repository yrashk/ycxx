// CHECKS: constant-index dependent-index fold copies
#include "../coverage-checks.h"
// #1127 [expr.prim.pack.index], [expr.prim.lambda.capture]: a pack-index-expression in a generic
// lambda names the enclosing function's pack. Its index can be constant or one of the lambda's
// own template parameters. GCC and Clang capture every element by copy, whichever is selected.
// EXIT: 0
template <class T, T... V> struct seq {};

struct Counted {
  static inline int copies = 0;
  int v;
  Counted(int v) : v(v) {}
  Counted(const Counted& o) : v(o.v) { ++copies; }
};

template <class... Ts> auto constant(Ts... ts) {
  return [&]<int... Is>(seq<int, Is...>) { return ts...[0]; }(seq<int, 0, 1>{});
}
template <class... Ts> auto dependent(Ts... ts) {
  return [=]<int... Is>(seq<int, Is...>) { return (ts...[Is] + ...); }(seq<int, 1, 0>{});
}
template <class... Ts> auto fold(Ts... ts) {
  return [&]<int... Is>(seq<int, Is...>) { return (ts + ...); }(seq<int, 0, 1>{});
}
template <class... Ts> int first(Ts... ts) { return [=](auto) { return ts...[0].v; }(0); }
template <class... Ts> int first_plain(Ts... ts) { return [=] { return ts...[0].v; }(); }

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  int failures = 0;
  failures += checks.fail_if("constant-index", constant(1, 2) != 1);
  failures += checks.fail_if("dependent-index", dependent(3, 4) != 7);
  failures += checks.fail_if("fold", fold(1, 2) != 3);
  Counted a(4), b(5);
  Counted::copies = 0;
  const bool generic = first(a, b) == 4 && Counted::copies == 4;  // two arguments, two captures
  Counted::copies = 0;
  const bool plain = first_plain(a, b) == 4 && Counted::copies == 4;
  failures += checks.fail_if("copies", !generic || !plain);
  return failures;
}

int main() {
  Coverage checks;
  const int failures = exercise(checks);
  checks.report();
  return failures == 0 && checks.passed() ? 0 : 1;
}
