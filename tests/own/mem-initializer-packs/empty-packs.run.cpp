// CHECKS: scalar-value klass-value-v agg-value-a braced-value
#include "../coverage-checks.h"
// #1400: empty pack expansions in mem-initializers ([temp.variadic]: an empty expansion does
// not alter the syntactic interpretation of the construct). `value(args...)` with no arguments
// value-initializes the member ([dcl.init.general], `()` initializer): a scalar becomes zero and
// a class is default-constructed; and `value{args...}` becomes `value{}`. A base pack's empty
// `Bs(x)...` is in base-pack-empty.run.cpp.
// EXIT: 0
struct Counted { int v; Counted() : v(77) {} Counted(int x) : v(x) {} };
struct Agg { int a, b; };

template<class... A> struct ParenScalar {
  int value = 5;
  ParenScalar(A... args) : value(args...) {}
};
template<class... A> struct ParenClass {
  Counted value;
  ParenClass(A... args) : value(args...) {}
};
template<class... A> struct BracedAgg {
  Agg value;
  BracedAgg(A... args) : value{args...} {}
};
template<class... A> struct BracedScalar {
  int value = 5;
  BracedScalar(A... args) : value{args...} {}
};

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  ParenScalar<> scalar;
  checks.fail_if("scalar-value", (scalar.value != 0) ? true : false);
  ParenClass<> klass;
  checks.fail_if("klass-value-v", (klass.value.v != 77) ? true : false);
  BracedAgg<> agg;
  checks.fail_if("agg-value-a", (agg.value.a != 0 || agg.value.b != 0) ? true : false);
  BracedScalar<> braced;
  checks.fail_if("braced-value", (braced.value != 0) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
