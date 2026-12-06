// CHECKS: pick-nonnull-1 pick-nonnull-2 trailing-nonnull-3 trailing-nonnull-4 only
#include "../coverage-checks.h"
// #218: a dependent `__is_base_of` in a requires-clause, a trailing requires-clause and a
// nested-requirement is evaluated where satisfaction is checked ([temp.constr.atomic],
// [expr.prim.req.nested]), after the classes it names are complete.
// XFAIL: gcc GCC 16 rejects a type-trait built-in in a function template's signature (a vendor extension it does not mangle; Clang accepts).
struct Base {};

template<class T> requires __is_base_of(Base, T) int pick(T*) { return 1; }
int pick(...) { return 2; }

template<class T> int trailing(T*) requires __is_base_of(Base, T) { return 3; }
int trailing(...) { return 4; }

template<class T> concept Nested = requires { requires __is_base_of(Base, T); };
template<class T> requires Nested<T> struct Only { static constexpr int value = 5; };

struct Derived : Base {};
struct Other {};
static_assert(Nested<Derived> && !Nested<Other> && !Nested<int>);

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  checks.fail_if("pick-nonnull-1", (pick(static_cast<Derived*>(nullptr)) != 1) ? true : false);
  checks.fail_if("pick-nonnull-2", (pick(static_cast<Other*>(nullptr)) != 2) ? true : false);
  checks.fail_if("trailing-nonnull-3", (trailing(static_cast<Derived*>(nullptr)) != 3) ? true : false);
  checks.fail_if("trailing-nonnull-4", (trailing(static_cast<Other*>(nullptr)) != 4) ? true : false);
  const int final_status = Only<Derived>::value == 5 ? 0 : 5;
  checks.check("only", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
