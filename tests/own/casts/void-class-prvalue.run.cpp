// CHECKS: count destroyed
#include "../coverage-checks.h"
// [expr.static.cast]/6, [expr.cast]/4, [expr.context]/2, [class.temporary]: a class prvalue cast
// to void is a discarded-value expression. It is materialized and destroyed with the
// full-expression, in constant evaluation too, as libycxx's `(void)__ratio_check<_R1, _R2>{}`.
// EXIT: 0
struct Tag {};
template <class T> struct Check {
  static_assert(sizeof(T) > 0);
};

struct Counted {
  int* count;
  constexpr ~Counted() { ++*count; }
};

consteval int tags() {
  (void)Tag{};
  static_cast<void>(Tag());
  return 1;
}
template <class T> consteval int checked() {
  (void)Check<T>{};
  return 2;
}
constexpr int destroyed() {
  int count = 0;
  (void)Counted{&count};
  static_cast<void>(Counted{&count});
  return count;
}

static_assert(tags() == 1);
static_assert(checked<long>() == 2);
static_assert(destroyed() == 2);

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  int count = 0;
  (void)Counted{&count};
  checks.check("count", bool(count == 1));
  checks.check("destroyed", bool(destroyed() == 2));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
