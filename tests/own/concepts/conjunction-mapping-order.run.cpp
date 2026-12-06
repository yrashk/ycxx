// CHECKS: h1-from pick either
#include "../coverage-checks.h"
// [temp.constr.op]/2,3, [temp.constr.atomic]/3, #2156: a conjunction's second operand is checked,
// and its parameter mapping substituted, only when the first is satisfied; a disjunction's only
// when the first is not. Here the second operand's mapping names `size_v<T>`, whose
// instantiation is ill-formed for a `T` with no `Size` (as libycxx's `__tuple_from_other` reads
// `tuple_size_v` after `__tuple_like`, core/tuple.hpp).
template <class T> struct Size;
template <class T> constexpr int size_v = Size<T>::value;
template <int N> struct Seq {};

template <class T> struct Pair { int a, b; };
template <class T> struct Size<Pair<T>> { static constexpr int value = 2; };
template <class T> constexpr bool pair_like = false;
template <class T> constexpr bool pair_like<Pair<T>> = true;

template <class T, class S> concept Fits = sizeof(S) > 0;
template <class T> concept PairLike = pair_like<T>;
template <class T> concept FromPair = PairLike<T> && Fits<int, Seq<size_v<T>>>;
template <class T> constexpr bool scalar = false;
template <> constexpr bool scalar<int> = true;
template <class T> concept Scalar = scalar<T>;
template <class T> concept ScalarOrPair = Scalar<T> || Fits<int, Seq<size_v<T>>>;

struct Holder {
  int from = 0;
  template <class T> requires FromPair<T> Holder(T) : from(2) {}
  Holder(int) : from(1) {}
};

template <class T> requires FromPair<T> int pick(T) { return 2; }
template <class T> int pick(T) { return 1; }

template <class T> requires ScalarOrPair<T> int either(T) { return 1; }
int either(...) { return 0; }

struct Plain {
  int v;
};

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  Holder h1(7);
  Holder h2(Pair<int>{1, 2});
  checks.fail_if("h1-from", (h1.from != 1 || h2.from != 2) ? true : false);
  checks.fail_if("pick", (pick(Plain{0}) != 1 || pick(Pair<char>{}) != 2) ? true : false);
  checks.fail_if("either", (either(3) != 1 || either(Pair<int>{}) != 1) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
