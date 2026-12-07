// CHECKS: local-return prvalue-return parameter-return mutable-return xvalue-return local-bind
// CHECKS: mutable-bind xvalue-bind implicit-object base-subobject converted-temporary argument
#include "../coverage-checks.h"
// #2352 [dcl.init.ref]/5.1.2, /5.3.2, [over.match.ref]: a reference to a type that is not
// reference-related to the initializer's class binds to the result of the conversion function
// selected for it, when that result is reference-compatible: the object the function refers to,
// with no temporary. [over.ics.ref]/1: an argument binds the same way.
int g = 42, spare;
long other = 7;

struct Ref { operator const int&() const { return g; } };
struct Mutable { operator int&() { return g; } };
struct Moving { operator int&&() { return static_cast<int&&>(g); } };
// The implicit object parameter selects the candidate ([over.match.best.general]/2).
struct Both {
  operator const int&() { return g; }
  operator int&() const { return spare; }
};
struct Base { int value; };
struct Derived : Base {} derived;
struct ToDerived { operator Derived&() { return derived; } };
// A candidate's result must be reference-compatible: a long lvalue is converted instead.
struct ToLong { operator long&() { return other; } };

int take(int& r) { return &r == &g ? 0 : 1; }

const int& from_local() { Ref r; return r; }
const int& from_prvalue() { return Ref{}; }
const int& from_parameter(Ref r) { return r; }
int& from_mutable() { Mutable m; return m; }
const int& from_xvalue() { return Moving{}; }

int main() {
  ycxx_test::Checks<12> checks;
  checks.fail_if("local-return", (&from_local() != &g) ? true : false);
  checks.fail_if("prvalue-return", (&from_prvalue() != &g) ? true : false);
  checks.fail_if("parameter-return", (&from_parameter(Ref{}) != &g) ? true : false);
  checks.fail_if("mutable-return", (&from_mutable() != &g) ? true : false);
  checks.fail_if("xvalue-return", (&from_xvalue() != &g) ? true : false);
  const int& local = Ref{};
  checks.fail_if("local-bind", (&local != &g) ? true : false);
  Mutable m;
  int& lvalue = m;
  lvalue = 43;
  checks.fail_if("mutable-bind", (g != 43) ? true : false);
  int&& xvalue = Moving{};
  checks.fail_if("xvalue-bind", (&xvalue != &g) ? true : false);
  Both both;
  const int& selected = both;
  checks.fail_if("implicit-object", (&selected != &g) ? true : false);
  ToDerived to_derived;
  Base& base = to_derived;
  checks.fail_if("base-subobject", (&base != &derived) ? true : false);
  ToLong to_long;
  const int& converted = to_long;
  checks.fail_if("converted-temporary", (&converted == &g || converted != 7) ? true : false);
  checks.fail_if("argument", (take(m) != 0) ? true : false);
  checks.report();
  return checks.passed() ? 0 : 1;
}
