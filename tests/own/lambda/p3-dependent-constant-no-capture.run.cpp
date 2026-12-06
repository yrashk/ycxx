// CHECKS: draw-2 draw-12 key-9 key-true key-3
#include "../coverage-checks.h"
// A constexpr local of a function template whose initializer is value-dependent, or whose type is
// dependent, named in a lambda that does not capture it: the use is no odr-use, so it needs no
// capture, and its value is known in each instantiation ([basic.def.odr]/5,
// [expr.prim.lambda.capture]/8, [temp.dep.constexpr]). The shapes are libycxx's
// `__uniform_upto` (algo_mutate.hpp) and `__radix_sort` (algo_sort.hpp).
template <class T>
unsigned long long draw(T& g) {
  constexpr bool wide = sizeof(T) > 4;
  constexpr unsigned long long add = wide ? 10 : 1;
  auto d = [&g] {
    if constexpr (wide)
      return static_cast<unsigned long long>(g) + add;
    else
      return static_cast<unsigned long long>(g) + add;
  };
  return d();
}

template <class T> struct make_unsigned { using type = unsigned; };
template <> struct make_unsigned<signed char> { using type = unsigned char; };

template <bool Desc, class T>
typename make_unsigned<T>::type key(T x) {
  using U = typename make_unsigned<T>::type;
  constexpr U flip = sizeof(T) > 1 ? U(8) : U(1);
  auto k = [](T y) {
    U u = static_cast<U>(static_cast<U>(y) ^ flip);
    if constexpr (Desc)
      u = static_cast<U>(~u);
    return u;
  };
  return k(x);
}

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  int i = 1;
  long long l = 2;
  checks.fail_if("draw-2", (draw(i) != 2) ? true : false);
  checks.fail_if("draw-12", (draw(l) != 12) ? true : false);
  checks.fail_if("key-9", (key<false>(1) != 9) ? true : false);
  checks.fail_if("key-true", (key<true>(1) != ~9u) ? true : false);
  checks.fail_if("key-3", (key<false>(static_cast<signed char>(2)) != 3) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
