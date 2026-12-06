// CHECKS: b-d-v c-d-v f-v h-d-0-v j-m-d-v l-v n-t-v p-t-v r-d-v t-d-v u-d-v
#include "../../coverage-checks.h"
// The implicit move constructor ([class.copy.ctor]/8, /14, #244): declared when the class has no
// user-declared copy or move constructor, copy or move assignment or destructor, it moves each
// base and member with that subobject's own move constructor; an lvalue still selects the copy.
struct D {
  int v = 0;
  D() {}
  D(D&& o) : v(o.v + 100) {}
  D(const D& o) : v(o.v) {}
};
struct MoveOnly {
  int v = 0;
  MoveOnly() {}
  MoveOnly(MoveOnly&& o) : v(o.v + 100) {}
};
template <class T> T&& move(T& t) { return static_cast<T&&>(t); }

struct Member { D d; };
struct Base : D { int k = 7; };
struct Elements { D d[2]; };
struct Nested { Member m; int k = 0; };
struct MoveOnlyBase : MoveOnly {};
template <class T> struct Box { T t; };
// A copy assignment suppresses the implicit move: an rvalue copies.
struct Assigns { D d; Assigns() {} Assigns& operator=(const Assigns&) { return *this; } };

Member make() {
  Member m;
  return m;  // [class.copy.elision]/3: the local is moved from, unless elided
}

using Coverage = ycxx_test::Checks<11>;

static int exercise(Coverage& checks) {
  Member a;
  {
    Member b(move(a));
    checks.fail_if("b-d-v", (b.d.v != 100) ? true : false);
  }
  {
    Member c(a);
    checks.fail_if("c-d-v", (c.d.v != 0) ? true : false);
  }  // the copy
  Base e;
  {
    Base f(move(e));
    checks.fail_if("f-v", (f.v != 100 || f.k != 7) ? true : false);
  }
  Elements g;
  {
    Elements h(move(g));
    checks.fail_if("h-d-0-v", (h.d[0].v != 100 || h.d[1].v != 100) ? true : false);
  }
  Nested i;
  {
    Nested j(move(i));
    checks.fail_if("j-m-d-v", (j.m.d.v != 100) ? true : false);
  }
  MoveOnlyBase k;
  {
    MoveOnlyBase l(move(k));
    checks.fail_if("l-v", (l.v != 100) ? true : false);
  }
  Box<D> m;
  {
    Box<D> n(move(m));
    checks.fail_if("n-t-v", (n.t.v != 100) ? true : false);
  }
  Box<MoveOnly> o;
  {
    Box<MoveOnly> p(move(o));
    checks.fail_if("p-t-v", (p.t.v != 100) ? true : false);
  }
  struct Local { D d; } q;
  {
    Local r(move(q));
    checks.fail_if("r-d-v", (r.d.v != 100) ? true : false);
  }
  Assigns s;
  {
    Assigns t(move(s));
    checks.fail_if("t-d-v", (t.d.v != 0) ? true : false);
  }
  {
    Member u = make();
    checks.fail_if("u-d-v", (u.d.v != 0 && u.d.v != 100) ? true : false);
  }
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
