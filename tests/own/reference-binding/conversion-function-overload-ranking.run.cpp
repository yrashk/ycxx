// CHECKS: exact-reference nearer-base rvalue-ref added-cv promotion
#include "../coverage-checks.h"

// Under [over.ics.rank]/3.3, the second standard conversion breaks ties when the overloads
// use the same conversion function. Each overload returns a distinct marker (#2714).
struct Root {};
struct Base : Root {};
struct Derived : Base {} object;
struct ToDerived { operator Derived&() { return object; } };

int exact(Base&) { return 1; }
int exact(Derived&) { return 2; }
int nearer(Root&) { return 1; }
int nearer(Base&) { return 2; }

struct IntValue { operator int() { return 7; } };
int prefer_rvalue(const int&) { return 1; }
int prefer_rvalue(int&&) { return 2; }

int number = 7;
struct IntRef { operator int&() { return number; } };
int prefer_mutable(const int&) { return 1; }
int prefer_mutable(int&) { return 2; }

// In [over.ics.rank] example 8, promotion of short to int outranks conversion to float.
struct ShortValue { operator short() { return 7; } };
int promote(float) { return 1; }
int promote(int) { return 2; }

int main() {
  ycxx_test::Checks<5> checks;
  checks.fail_if("exact-reference", (exact(ToDerived{}) != 2) ? true : false);
  checks.fail_if("nearer-base", (nearer(ToDerived{}) != 2) ? true : false);
  checks.fail_if("rvalue-ref", (prefer_rvalue(IntValue{}) != 2) ? true : false);
  checks.fail_if("added-cv", (prefer_mutable(IntRef{}) != 2) ? true : false);
  checks.fail_if("promotion", (promote(ShortValue{}) != 2) ? true : false);
  checks.report();
  return checks.passed() ? 0 : 1;
}
