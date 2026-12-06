// CHECKS: e-swap-with a-f a-g
#include "../coverage-checks.h"
// #2564: a constant condition in a class template's member function whose parameters are of the
// current instantiation ([stmt.if]/2, [temp.dep.type]). The condition names none of them, so the
// evaluation imports no object for them; libycxx's expected::__swap_value_with_error has this
// shape (`if constexpr (__cfg::exceptions)` beside `expected& __rhs`).
// EXIT: 0
template <class T> struct Empty {
  int swap_with(Empty& rhs) {
    if constexpr (true) return 1;
    return 0;
  }
};
template <class T> struct Field {
  int v;
  constexpr int size() const { return 3; }
  int f(Field& rhs, Field by_value, const Field& c) {
    auto body = [&] { return rhs.v + by_value.v + c.v; };
    if constexpr (sizeof(T) > 0) return body();
    return 0;
  }
  int g(Field& rhs) {
    if constexpr (Field{}.size() == 3) return rhs.v;
    return 0;
  }
};
using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  Empty<int> e;
  Field<int> a{1};
  checks.fail_if("e-swap-with", (e.swap_with(e) != 1) ? true : false);
  checks.fail_if("a-f", (a.f(a, a, a) != 3) ? true : false);
  checks.fail_if("a-g", (a.g(a) != 1) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
