// CHECKS: const-reference-receiver mutable-reference-receiver by-value-receiver
// CHECKS: rvalue-reference-receiver qualified-member-lookup operators
// CHECKS: out-of-class-and-function-pointer inherited-explicit-object
#include "../coverage-checks.h"
// #312: explicit object member functions ([dcl.fct]/6). The object expression is the first
// argument ([over.match.funcs.general]/4, [expr.call]/7), by reference or by value; the function
// has no `this`, and `&S::f` is an ordinary pointer to function ([expr.unary.op]/3).
// EXIT: 0
struct S {
  int v = 2;
  int get(this const S& self) { return self.v; }
  int bump(this S& self, int by) { return self.v += by; }
  int copy(this S self) { return ++self.v; }  // a copy: the object is unchanged
  int moved(this S&& self) { return self.v * 10; }
  int twice(this const S& self) { return self.get() * 2; }  // a call through the parameter
  int implicit() const { return get() + 1; }  // `(*this).get()` ([class.mfct.non.static]/2)
  int operator+(this const S& a, int b) { return a.v + b; }
  int operator-(this const S& a) { return -a.v; }
  int operator()(this const S& self, int x) { return self.v * x; }
  int outside(this const S& self, int x);
};
int S::outside(this const S& self, int x) { return self.v - x; }

struct D : S {};  // `this const S&` binds a derived object to its base

int (*get_pointer)(const S&) = &S::get;
int (*outside_pointer)(const S&, int) = &S::outside;

using Coverage = ycxx_test::Checks<8>;

int exercise(Coverage& checks) {
  S s;
  const S cs;
  S* p = &s;
  if (checks.fail_if("const-reference-receiver", s.get() != 2 || cs.get() != 2 || p->get() != 2 || S{}.get() != 2))
    return 1;
  if (checks.fail_if("mutable-reference-receiver", s.bump(3) != 5 || s.v != 5 || p->bump(1) != 6))
    return 2;
  if (checks.fail_if("by-value-receiver", s.copy() != 7 || s.v != 6))
    return 3;
  if (checks.fail_if("rvalue-reference-receiver", S{}.moved() != 20 || static_cast<S&&>(s).moved() != 60))
    return 4;
  if (checks.fail_if("qualified-member-lookup", s.twice() != 12 || s.implicit() != 7))
    return 5;
  if (checks.fail_if("operators", s + 1 != 7 || -s != -6 || s(2) != 12))
    return 6;
  if (checks.fail_if("out-of-class-and-function-pointer", s.outside(1) != 5 || get_pointer(s) != 6 || outside_pointer(cs, 2) != 0))
    return 7;
  D d;
  if (checks.fail_if("inherited-explicit-object", d.get() != 2 || d.outside(2) != 0))
    return 8;
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status;
}
