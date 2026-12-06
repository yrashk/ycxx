// CHECKS: c-f d-g b-b a-a
#include "../coverage-checks.h"
// #1794 [class.derived.general]/1: a class template's base-specifier-list has several bases, each
// laid out, found by lookup and converted to, one of them dependent. Unqualified names of the
// bases' members are #1793's; a polymorphic base beside another is in
// template-multiple-bases-polymorphic.accept.cpp.
// EXIT: 0
struct A { int a = 1; };
struct B { int b = 2; };
template <class T> class C : public A, public B {
public:
  int f() { return this->a + this->b; }
};
template <class T> struct D : T, B { int d = 4; int g() { return this->a + this->b + d; } };
using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  C<int> c;
  D<A> d;
  B& b = d;
  A* a = &c;
  checks.check("c-f", bool(c.f() == 3));
  checks.check("d-g", bool(d.g() == 7));
  checks.check("b-b", bool(b.b == 2));
  checks.check("a-a", bool(a->a == 1));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
