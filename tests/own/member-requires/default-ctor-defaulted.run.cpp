// CHECKS: a-value b-value-n
#include "../coverage-checks.h"
// #1417 [class.default.ctor], [special], [class.prop], [dcl.fct.def.default]: a constrained
// defaulted default constructor (`S() requires C<T> = default;`) next to a constrained
// user-provided one; the eligible one decides both behavior and triviality.
template<class T> concept Trivial = __is_trivially_constructible(T);

struct Counted {
  int n;
  Counted() : n(42) {}
};

template<class T>
struct Slot {
  T value;
  int mark;
  Slot() requires Trivial<T> = default;
  Slot() requires (!Trivial<T>) : value(), mark(7) {}
};

static_assert(__is_trivially_constructible(Slot<int>));
static_assert(!__is_trivially_constructible(Slot<Counted>));
static_assert(__is_constructible(Slot<int>));
static_assert(__is_constructible(Slot<Counted>));

Slot<int> a;   // static storage: zero-initialized, then the defaulted constructor does nothing

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  Slot<Counted> b;
  checks.fail_if("a-value", (a.value != 0 || a.mark != 0) ? true : false);
  checks.fail_if("b-value-n", (b.value.n != 42 || b.mark != 7) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
