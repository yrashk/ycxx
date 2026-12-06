// CHECKS: made copied s called ends
#include "../../coverage-checks.h"
// #157, #338 [temp.inst], [dcl.fct.def.default]: defaulted members that only a closure uses, of a
// variable template's specialization or of a class template's static member, are defined.
// EXIT: 0
int ends = 0;
struct N {
  int v;
  N(int x = 1) : v(x) {}
  N(const N& o) : v(o.v + 1) {}
  N& operator=(const N& o) { v = o.v + 10; return *this; }
  ~N() { ++ends; }
};
struct A { N n; A() = default; A(const A&) = default; A& operator=(const A&) = default; ~A() = default; };
struct B { A a; B() = default; B(const B&) = default; B& operator=(const B&) = default; ~B() = default; };
struct V { N n; V(const V&) = default; V(int) {} virtual int g() { return 4; } virtual ~V() = default; };
struct W : V { W() : V(1) {} W(const W&) = default; int g() override { return 5; } };

template <class T> constexpr auto made = [] { T c; return c.a.n.v; };
template <class T> constexpr auto copied = [](const T& a) { T b(a); return b.a.n.v; };
template <class T> constexpr auto called = [](const T& a) { T b(a); return b.g(); };
template <class T> struct S {
  static constexpr auto copy = [](const T& a) { T b(a); return b.a.n.v; };
  static constexpr auto assign = [](T& c, const T& a) { c = a; return c.a.n.v; };
};

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  checks.fail_if("made", (made<B>() != 1) ? true : false);
  B b;
  checks.fail_if("copied", (copied<B>(b) != 2 || S<B>::copy(b) != 2) ? true : false);
  B c;
  checks.fail_if("s", (S<B>::assign(c, b) != 11) ? true : false);
  W w;
  checks.fail_if("called", (called<W>(w) != 5) ? true : false);
  const int final_status = ends == 4 ? 0 : 5;
  checks.check("ends", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
