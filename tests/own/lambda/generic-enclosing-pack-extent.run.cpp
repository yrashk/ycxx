// CHECKS: enclosing-pack nested-enclosing-packs
#include "../coverage-checks.h"
// #1127 [expr.sizeof]/5, [expr.prim.lambda.closure], [temp.variadic]
template <class... Values>
unsigned long count(Values... values) {
  return [=](auto base) { return base + sizeof...(values); }(1ul);
}

template <class... Values>
unsigned long nested_count(Values... values) {
  return [](auto base) {
    return [](auto step) { return step + sizeof...(values); }(base);
  }(2ul);
}

using Coverage = ycxx_test::Checks<2>;

int exercise(Coverage& checks) {
  checks.check("enclosing-pack", !(count() != 1 || count(1, 'a') != 3));
  checks.check("nested-enclosing-packs", !(nested_count() != 2 || nested_count(1, 'a', 2ul) != 5));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
