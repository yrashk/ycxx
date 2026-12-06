// CHECKS: static-cast-d-static-cast static-cast-d-static-cast-2 static-cast-m from-pointer
// CHECKS: from-pointer-null r-value outer-last static-cast-b category static-cast-static-cast
// CHECKS: private-derived-check
#include "../coverage-checks.h"
// [expr.static.cast], [conv.ptr], [class.access.base] (#199).
struct Prefix { int tag; };
struct Base { int value; };
struct Middle : Prefix, Base { int mid; };
struct Lead { long lead; };
struct Derived : Lead, Middle { int last; };
struct OuterLead { long marker; };
struct Outer : OuterLead, Derived { Base member; };

int calls;
Base* get_pointer(Base* p) { ++calls; return p; }
Base& get_lvalue(Base& r) { ++calls; return r; }
Derived* from_pointer(Base* const p) { return static_cast<Derived*>(get_pointer(p)); }
Derived& from_reference(Base& r) { return static_cast<Derived&>(get_lvalue(r)); }

int category(Derived&) { return 1; }
int category(Derived&&) { return 2; }
int category(const volatile Derived&) { return 3; }

class PrivateDerived : Base {
public:
  static bool check(PrivateDerived& d) {
    ::Base* b = &d;
    return static_cast<PrivateDerived*>(b) == &d;
  }
};

using Coverage = ycxx_test::Checks<11>;

static int exercise(Coverage& checks) {
  Outer outer{};
  Derived* d = &outer;
  Middle* m = d;
  Base* b = m;
  checks.fail_if("static-cast-d-static-cast", (static_cast<void*>(d) == static_cast<void*>(&outer)) ? true : false);
  checks.fail_if("static-cast-d-static-cast-2", (static_cast<void*>(d) == static_cast<void*>(m)) ? true : false);
  checks.fail_if("static-cast-m", (static_cast<void*>(m) == static_cast<void*>(b)) ? true : false);
  checks.fail_if("from-pointer", (from_pointer(b) != d || calls != 1) ? true : false);
  checks.fail_if("from-pointer-null", (from_pointer(nullptr) != nullptr || calls != 2) ? true : false);
  Derived& r = from_reference(*b);
  checks.fail_if("r-value", (&r != d || calls != 3) ? true : false);
  r.last = 23;
  r.value = 19;
  checks.fail_if("outer-last", (outer.last != 23 || b->value != 19) ? true : false);
  checks.fail_if("static-cast-b", (static_cast<const volatile Derived*>(b) != d) ? true : false);
  checks.fail_if("category", (category(static_cast<Derived&>(*b)) != 1 || category(static_cast<const volatile Derived&>(*b)) != 3) ? true : false);
  checks.fail_if("static-cast-static-cast", (static_cast<Derived*>(static_cast<Middle*>(b)) != d) ? true : false);
  PrivateDerived private_derived{};
  checks.fail_if("private-derived-check", (!PrivateDerived::check(private_derived)) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
