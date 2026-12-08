// CHECKS: first first-den counter
#include "../coverage-checks.h"
// [temp.param]/13, [temp.arg.nontype]/4: symbols that name a value of a class declared in a
// hidden namespace. GCC 16.2 and Clang 23.1 make the parameter object, the function template
// specialization and the static data member hidden; ycxx refuses them in native output.
// XFAIL: ycxx hidden symbols for class values of attributed classes (#317)
// EXIT: 0
namespace [[gnu::visibility("hidden")]] lib {
struct Value { long num; long den; bool ok; };
}

template <lib::Value V> const lib::Value* address() { return &V; }
template <lib::Value V> struct Counter { static inline int count = 0; };

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  const lib::Value* first = address<lib::Value{1, 2, true}>();
  const lib::Value* second = address<lib::Value{1, 2, true}>();
  ++Counter<lib::Value{3, 4, true}>::count;
  checks.check("first", bool(first == second));
  checks.check("first-den", bool(first->den == 2));
  checks.check("counter", bool(Counter<lib::Value{3, 4, true}>::count == 1));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
