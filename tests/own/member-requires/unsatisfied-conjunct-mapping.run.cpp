// CHECKS: a-f a-g d-f
#include "../coverage-checks.h"
// #2170: a non-template member's requires-clause is not instantiated with its class
// ([temp.inst]/17). Its conjuncts are checked in order ([temp.constr.op]/2), so a mapping after an
// unsatisfied conjunct, here `Seq<size_v<T>>` with `Size<T>` incomplete, is never instantiated.
// A clause that can be satisfied keeps its whole normal form for subsumption
// ([temp.constr.order]).
// EXIT: 0
template <class T> struct Size;
template <class T> constexpr int size_v = Size<T>::value;
template <> struct Size<long> { static constexpr int value = 2; };
template <int N> struct Seq {};
template <class T> constexpr bool pair_like = false;
template <> constexpr bool pair_like<long> = true;
template <class T, class S> concept Fits = sizeof(S) > 0;
template <class T> concept FromPair = pair_like<T> && Fits<int, Seq<size_v<T>>>;
template <class T> concept Wide = sizeof(T) >= 8;
template <class T> concept WidePair = Wide<T> && FromPair<T>;

template <class U> struct A {
  int f() requires FromPair<U> { return 2; }
  int f() { return 1; }
  int g() requires Wide<U> { return 3; }
  int g() requires WidePair<U> { return 4; }
  int g() { return 5; }
  A() = default;
  A(const A&) requires FromPair<U> {}
  A(const A&) = default;
};

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  A<int> a;
  A<long> b;
  A<int> c = a;
  checks.fail_if("a-f", (a.f() != 1 || b.f() != 2 || c.f() != 1) ? true : false);
  // WidePair<long> subsumes Wide<long>: the more constrained member is chosen.
  checks.fail_if("a-g", (a.g() != 5 || b.g() != 4) ? true : false);
  A<long> d = b;
  const int final_status = d.f() == 2 ? 0 : 3;
  checks.check("d-f", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
