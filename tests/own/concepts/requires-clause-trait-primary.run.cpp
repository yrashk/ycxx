// CHECKS: f-result-1 f-result-2 v-result s g-result
#include "../coverage-checks.h"
// #218: a type-trait built-in is a primary-expression, so it can be a requires-clause's operand
// without parentheses ([temp.pre]/9). Its parenthesized operands are not the declarator's
// parameters: the template that follows is still declared.
// XFAIL: gcc GCC 16 rejects a type-trait built-in in a function template's signature (a vendor extension it does not mangle; Clang accepts).
template<class T> requires __is_same(T, int) int f(T*) { return 1; }
int f(const void*) { return 2; }

template<class T> requires __is_class(T) && __is_empty(T) constexpr int v = 3;

template<class T> requires __is_same(T, long) struct S { static constexpr int value = 4; };

template<class T>
requires __is_same(T, char) || __is_same(T, signed char)
int g(T) { return 5; }

struct Empty {};

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  int i = 0;
  long l = 0;
  checks.fail_if("f-result-1", (f(&i) != 1) ? true : false);
  checks.fail_if("f-result-2", (f(&l) != 2) ? true : false);
  checks.fail_if("v-result", (v<Empty> != 3) ? true : false);
  checks.fail_if("s", (S<long>::value != 4) ? true : false);
  const int final_status = g('x') == 5 ? 0 : 6;
  checks.check("g-result", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
