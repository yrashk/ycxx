// CHECKS: a-v evaluated s
#include "../coverage-checks.h"
// #340: a static data member template named through an object, `object.v<args>` and
// `pointer->v<args>`, whose object expression is evaluated and discarded ([expr.ref]/2,
// [temp.mem]); and initializers with lambdas, whose closure types the member template's
// specializations own, with a deduced type ([expr.prim.lambda.closure], [dcl.type.auto.deduct]).
// EXIT: 0
struct A {
  template <class T> static constexpr int v = sizeof(T);
  template <class T> inline static int n = 0;
};
template <class C> struct S {
  template <class T> static constexpr auto f = [](T x) { return x + C(1); };
  template <class T> static constexpr int sq = [](int x) { return x * x; }(sizeof(T));
};
struct N {
  template <class T> static constexpr int sq = [](int x) { return x * x; }(sizeof(T));
};
int evaluated = 0;
A& object() {
  ++evaluated;
  static A a;
  return a;
}
static_assert(S<int>::sq<long> == 64 && N::sq<int> == 16);
using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  A a;
  A* p = &a;
  checks.fail_if("a-v", (a.v<int> + p->v<char> != 5) ? true : false);
  object().n<long> = 3;
  checks.fail_if("evaluated", (evaluated != 1 || A::n<long> != 3 || p->n<long> != 3) ? true : false);
  const int final_status = S<int>::f<long>(2) == 3 ? 0 : 3;
  checks.check("s", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
