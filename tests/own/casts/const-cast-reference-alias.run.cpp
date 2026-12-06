// CHECKS: calls value category
#include "../coverage-checks.h"
// #1424, [expr.const.cast]: select the requested glvalue category without a temporary.
template<class T>
T& writable(const T& view) {
  return const_cast<T&>(view);
}

int value = 3;
int calls = 0;

const int& observe() {
  ++calls;
  return value;
}

int category(int&) { return 1; }
int category(int&&) { return 2; }

static_assert(__is_same(decltype(const_cast<int&>(observe())), int&));
static_assert(__is_same(decltype(const_cast<int&&>(observe())), int&&));
static_assert(__is_same(decltype(const_cast<const volatile int&>(value)), const volatile int&));

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  int& lvalue = writable(observe());
  int&& xvalue = const_cast<int&&>(observe());
  int&& from_xvalue = const_cast<int&&>(static_cast<const int&&>(observe()));
  checks.fail_if("calls", (calls != 3 || &lvalue != &value || &xvalue != &value || &from_xvalue != &value) ? true : false);
  lvalue = 7;
  xvalue = 11;
  checks.fail_if("value", (value != 11) ? true : false);
  const int final_status = category(const_cast<int&>(observe())) == 1 &&
         category(const_cast<int&&>(observe())) == 2 && calls == 5 ? 0 : 3;
  checks.check("category", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
