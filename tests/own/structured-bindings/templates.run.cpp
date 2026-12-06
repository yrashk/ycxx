// CHECKS: f-result walk-14 walk-6 v-value first-of
#include "../coverage-checks.h"
// #285. Structured bindings in templates and generic lambdas bind when the initializer's type is
// known, at instantiation ([dcl.struct.bind], [temp.dep]).
#include <utility>
struct S {
  int a;
  long b;
};
template <class C> long walk(const C& c) {
  long t = 0;
  for (auto& [k, v] : c) t += k * v;
  return t;
}
template <class T> auto first_of(T&& t) {
  auto&& [x, y] = static_cast<T&&>(t);
  return x;
}
template <class T> auto& first_ref(T& t) {
  auto& [x, y] = t;
  return x;
}
using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  auto f = [](auto p) {
    auto [x, y] = p;
    return x + y;
  };
  checks.fail_if("f-result", (f(std::pair<int, int>{1, 2}) != 3 || f(S{3, 4}) != 7) ? true : false);
  std::pair<int, int> ps[] = {{1, 2}, {3, 4}};
  checks.fail_if("walk-14", (walk(ps) != 14) ? true : false);
  S ss[] = {{2, 3}};
  checks.fail_if("walk-6", (walk(ss) != 6) ? true : false);
  int v = 5;
  std::pair<int&, int> pr{v, 1};
  first_ref(pr) = 6;
  checks.fail_if("v-value", (v != 6) ? true : false);
  const int final_status = first_of(std::pair<int, int>{7, 8}) == 7 ? 0 : 5;
  checks.check("first-of", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
