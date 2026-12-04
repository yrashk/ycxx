// The other side of member-template-value-params.run.cpp, compiled by Clang: declarations only,
// so every call below names a specialization defined by the test's object.
template <int... I> struct seq { int pad; };
template <int N> struct ci { static constexpr int value = N; int pad; };

template <class... T> struct S {
  template <int N> static int one(ci<N>);
  template <int... I> static int pack(seq<I...>);
  template <int... I> static ci<sizeof...(I)> count(seq<I...>);
};
template <class T> struct P {
  template <class A, int... I1, int... I2> T two(A a, seq<I1...>, seq<I2...>);
  T v;
};

int peer() {
  if (S<int, char>::one(ci<3>{}) != 3 || S<int>::pack(seq<1, 2, 3>{}) != 3) return 11;
  if (S<long>::count(seq<4, 5>{}).value != 2) return 12;
  P<int> p{100};
  return p.two(1000, seq<1, 2>{}, seq<3>{}) == 1121 ? 0 : 13;
}
