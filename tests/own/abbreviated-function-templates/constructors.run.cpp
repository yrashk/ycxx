// CHECKS: a out w d-c mixed pack copied-n
#include "../coverage-checks.h"
// A placeholder parameter makes a constructor an abbreviated constructor template ([dcl.fct]/22,
// [class.ctor], #286), in a class or a class template, defined in the class or out of it.
template <class T> concept Small = sizeof(T) <= 4;
struct Tag {};

struct A {
  int n;
  A(int, auto&& x) : n(sizeof(x)) {}
  A(Tag, Small auto x) : n(int(sizeof(x)) + 100) {}
};

// Out of the class: the definition's invented parameters make its template-head.
struct Out {
  int n;
  Out(auto x);
};
Out::Out(auto x) : n(sizeof(x)) {}

// A member class's constructor, with `explicit` and `noexcept`.
class Outer {
  struct Inner {
    int n;
    explicit Inner(Tag, auto&&) noexcept : n(1) {}
  };
public:
  static int make() { Inner i(Tag{}, 1); return i.n; }
};

// In a class template, the invented parameter belongs to the constructor's own head.
template <class C> struct W {
  int n;
  W(auto x) : n(int(sizeof(x) + sizeof(C))) {}
};

// Deduction from the constructor ([over.match.class.deduct]): the invented parameter is deduced
// along with the class template's.
template <class C> struct Deduced {
  C c;
  Deduced(C x, auto) : c(x) {}
};

// Mixed with an explicit template-head: the invented parameter follows `U`.
struct Mixed {
  int n;
  template <class U> Mixed(U u, auto v) : n(int(sizeof(u) + sizeof(v))) {}
};

struct Constant {
  int n;
  constexpr Constant(auto x) : n(sizeof(x)) {}
};
static_assert(Constant(1).n == 4 && Constant('c').n == 1);

struct Nothrow {
  Nothrow(auto&&) noexcept {}
};
static_assert(noexcept(Nothrow(1)));

struct Pack {
  int n;
  Pack(auto... xs) : n(sizeof...(xs)) {}
};

struct Converting {
  int n;
  Converting(auto x) : n(sizeof(x)) {}
};
Converting copied = 1.0;

using Coverage = ycxx_test::Checks<7>;

static int exercise(Coverage& checks) {
  checks.fail_if("a", (A(1, 2).n != 4 || A(Tag{}, 'c').n != 101) ? true : false);
  checks.fail_if("out", (Out(2.0).n != 8 || Outer::make() != 1) ? true : false);
  checks.fail_if("w", (W<char>(1).n != 5 || W<int>('c').n != 5) ? true : false);
  Deduced d(3, 2.0);
  checks.fail_if("d-c", (d.c != 3) ? true : false);
  checks.fail_if("mixed", (Mixed(1, 2.0).n != 12) ? true : false);
  checks.fail_if("pack", (Pack().n != 0 || Pack(1, 2.0, 'c').n != 3) ? true : false);
  checks.fail_if("copied-n", (copied.n != 8) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
// EXIT: 0
