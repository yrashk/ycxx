// CHECKS: s-3 s-2 p-two peer
#include "../coverage-checks.h"
// A member template of a class template whose signature names its own non-type parameters, as
// libycxx's `pair` does in its private `index_sequence<_I1...>` constructor (`core/pair.hpp:224`).
// Its parameters are `T_` relative to the member template's own level: `X T_ E`, `X sp T_ E` and
// `X sZ T_ E` (Itanium C++ ABI §5.1.5.7, §5.1.6). From #2136. The Clang peer only declares the
// templates, so its calls link against the specializations this object defines. `P::two` is a
// member function, not a constructor: Clang emits only the base-object constructor for a call it
// can satisfy with it, so a declaration-only peer would not link against Clang's own object.
// PEER: member-template-value-params-peer.cpp
// EXIT: 0
template <int... I> struct seq { int pad; };
template <int N> struct ci { static constexpr int value = N; int pad; };

template <class... T> struct S {
  template <int N> static int one(ci<N>) { return N; }
  template <int... I> static int pack(seq<I...>) { return sizeof...(I); }
  template <int... I> static ci<sizeof...(I)> count(seq<I...>) { return {}; }
};
template <class T> struct P {
  template <class A, int... I1, int... I2> T two(A a, seq<I1...>, seq<I2...>) { return v + a + sizeof...(I1) * 10 + sizeof...(I2); }
  T v;
};

int peer();

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  checks.fail_if("s-3", (S<int, char>::one(ci<3>{}) != 3 || S<int>::pack(seq<1, 2, 3>{}) != 3) ? true : false);
  checks.fail_if("s-2", (S<long>::count(seq<4, 5>{}).value != 2) ? true : false);
  P<int> p{100};
  checks.fail_if("p-two", (p.two(1000, seq<1, 2>{}, seq<3>{}) != 1121) ? true : false);
  const int final_status = peer();
  checks.check("peer", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
