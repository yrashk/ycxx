// CHECKS: wrap-7 wrap-8 wrap-negative-1 wrap-1 wrap-0 wrap-0-2 wrap-1-2 wrap-0-3 wrap-0-4
#include "../coverage-checks.h"
// #1417 [dcl.decl.general], [expr.prim.req], [expr.prim.req.nested], [temp.constr.atomic]: a
// trailing requires-clause written as a requires-expression (`requires requires ...`), with a
// simple, a type, a compound and a nested requirement; an invalid expression or type makes
// the constraint unsatisfied rather than ill-formed.
template<class A, class B> inline constexpr bool same = false;
template<class A> inline constexpr bool same<A, A> = true;
template<class A, class B> concept SameAs = same<A, B>;

struct Speaker {
  using tag = int;
  int speak() const { return 7; }
};
struct Chatty {
  using tag = char;
  long speak() const { return 8; }
};
struct Mute {};

template<class T>
struct Wrap {
  T t;
  int talk() const requires requires(const T& x) { x.speak(); } { return int(t.speak()); }
  int talk() const requires (!requires(const T& x) { x.speak(); }) { return -1; }

  static int tagged() requires requires { typename T::tag; requires sizeof(typename T::tag) == 4; } {
    return 1;
  }
  static int tagged() requires (!requires { typename T::tag; requires sizeof(typename T::tag) == 4; }) {
    return 0;
  }

  static int returns_int() requires requires(const T& x) { { x.speak() } -> SameAs<int>; } { return 1; }
  static int returns_int() requires (!requires(const T& x) { { x.speak() } -> SameAs<int>; }) { return 0; }
};

using Coverage = ycxx_test::Checks<9>;

static int exercise(Coverage& checks) {
  checks.fail_if("wrap-7", (Wrap<Speaker>{}.talk() != 7) ? true : false);
  checks.fail_if("wrap-8", (Wrap<Chatty>{}.talk() != 8) ? true : false);
  checks.fail_if("wrap-negative-1", (Wrap<Mute>{}.talk() != -1) ? true : false);
  checks.fail_if("wrap-1", (Wrap<Speaker>::tagged() != 1) ? true : false);
  checks.fail_if("wrap-0", (Wrap<Chatty>::tagged() != 0) ? true : false);
  checks.fail_if("wrap-0-2", (Wrap<Mute>::tagged() != 0) ? true : false);
  checks.fail_if("wrap-1-2", (Wrap<Speaker>::returns_int() != 1) ? true : false);
  checks.fail_if("wrap-0-3", (Wrap<Chatty>::returns_int() != 0) ? true : false);
  checks.fail_if("wrap-0-4", (Wrap<Mute>::returns_int() != 0) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
