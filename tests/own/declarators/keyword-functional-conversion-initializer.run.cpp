// CHECKS: both-s one-s sized-s aligned-s cast-p unqualified-p-n allocated-n nothrow-b negated-b
// CHECKS: self
#include "../coverage-checks.h"
// #2598 [dcl.ambig.res], [dcl.decl.general]: `T(static_cast<U>(e))` and the like cannot be a
// parameter declaration, since no declarator begins with these keywords or with `!`, so
// `md v(month(static_cast<unsigned>(m)))` declares an object, not a function.
// EXIT: 0
struct month {
  explicit month(unsigned v) : v(v) {}
  unsigned v;
};
struct day {
  explicit day(unsigned v) : v(v) {}
  unsigned v;
};
struct md {
  md(month m, day d) : s(m.v + d.v) {}
  explicit md(month m) : s(m.v) {}
  unsigned s;
};

struct Base {
  virtual ~Base() = default;
  unsigned n = 9;
};
struct Derived : Base {};
struct Ptr {
  explicit Ptr(const Base* p) : p(p) {}
  const Base* p;
};
struct Count {
  explicit Count(int* p) : n(*p) { delete p; }
  int n;
};
struct Flag {
  explicit Flag(bool b) : b(b) {}
  bool b;
};
struct Self {
  int k = 4;
  int own() const {
    const Ptr p(Ptr(reinterpret_cast<const Base*>(this)));
    const Flag same(Flag(this == reinterpret_cast<const Self*>(p.p)));
    return same.b ? k : 0;
  }
};

int no_throw() noexcept { return 0; }

using Coverage = ycxx_test::Checks<10>;

static int exercise(Coverage& checks) {
  int m = 1, d = 2;
  const md both(month(static_cast<unsigned>(m)), day(static_cast<unsigned>(d)));
  checks.fail_if("both-s", (both.s != 3) ? true : false);
  md one(month(static_cast<unsigned>(m)));
  checks.fail_if("one-s", (one.s != 1) ? true : false);
  md sized(month(sizeof m));
  checks.fail_if("sized-s", (sized.s != sizeof(int)) ? true : false);
  md aligned(month(alignof(double)));
  checks.fail_if("aligned-s", (aligned.s != alignof(double)) ? true : false);

  const Derived object;
  const Base* base = &object;
  Ptr cast(Ptr(static_cast<const Derived*>(base)));
  checks.fail_if("cast-p", (cast.p != base) ? true : false);
  Ptr unqualified(Ptr(const_cast<Base*>(base)));
  checks.fail_if("unqualified-p-n", (unqualified.p->n != 9) ? true : false);

  Count allocated(Count(new int(7)));
  checks.fail_if("allocated-n", (allocated.n != 7) ? true : false);
  Flag nothrow(Flag(noexcept(no_throw())));
  checks.fail_if("nothrow-b", (!nothrow.b) ? true : false);
  Flag negated(Flag(!m));
  checks.fail_if("negated-b", (negated.b) ? true : false);
  const int final_status = Self{}.own() == 4 ? 0 : 10;
  checks.check("self", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
