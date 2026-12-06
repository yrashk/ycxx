// CHECKS: indexed-return-type indexed-parameter-type forwarded-reference indexed-value-return
// CHECKS: member-result-types member-functions static-member-result
#include "../../coverage-checks.h"
// #297: pack-index-expressions in function template signatures: `decltype(t...[I])` and
// `decltype((t...[I]))` as trailing return types, the declared type of the selected parameter and
// an lvalue reference to it ([dcl.type.decltype]/1); and a non-type pack's element as a template
// argument of the return type, with a literal, a parameter or a `sizeof...` index; also in a
// member template indexing its class's pack, which is bound before the index is.
// EXIT: 0
template <int I, class... Ts> auto pick(Ts... ts) -> decltype(ts...[I]) { return ts...[I]; }
template <class... Ts> auto ref(Ts&&... ts) -> decltype((ts...[0])) { return ts...[0]; }
template <class... Ts> auto fwd(Ts&&... ts) -> decltype(ts...[1]) { return static_cast<decltype(ts...[1])>(ts...[1]); }
template <class T, T... Vs> auto value() -> decltype(Vs...[0]) { return Vs...[0]; }
template <int... Vs> struct X { static constexpr int v = (Vs + ... + 0); };
template <int I, int... Vs> X<Vs...[I]> at(X<Vs...>) { return {}; }
template <int... Vs> X<Vs...[0]> head(X<Vs...>) { return {}; }
template <int... Vs> X<Vs...[sizeof...(Vs) - 1]> tail(X<Vs...>) { return {}; }
template <int... V> struct A {
  template <int I> static int g() { return V...[I]; }
  template <class... Ts> static int h(Ts... ts) { return ts...[V...[0]]; }
  template <int I> static X<V...[I]> s() { return {}; }
};

template <class T, class U> constexpr bool same = false;
template <class T> constexpr bool same<T, T> = true;

using Coverage = ycxx_test::Checks<7>;

int exercise(Coverage& checks) {
  static_assert(same<decltype(pick<1>(1, 'c', 2.0)), char>);
  checks.check("indexed-return-type", !(pick<2>(1, 'c', 2.5) != 2.5));
  int z = 3;
  static_assert(same<decltype(ref(z, 2)), int&>);
  ref(z, 2) = 0;
  checks.check("indexed-parameter-type", !(z != 0));
  static_assert(same<decltype(fwd(z, 2)), int&&>);
  checks.check("forwarded-reference", !(fwd(z, 2) != 2));
  static_assert(same<decltype(value<char, 'a', 'b'>()), char>);
  checks.check("indexed-value-return", !(value<char, 'a', 'b'>() != 'a'));
  static_assert(same<decltype(at<1>(X<4, 5, 6>{})), X<5>>);
  static_assert(same<decltype(head(X<7, 8>{})), X<7>> && same<decltype(tail(X<1, 2, 3>{})), X<3>>);
  checks.check("member-result-types", !(at<1>(X<4, 5, 6>{}).v + head(X<7, 8>{}).v * 10 + tail(X<1, 2, 3>{}).v * 100 != 375));
  checks.check("member-functions", !(A<3, 4>::g<1>() != 4 || A<1>::h(5, 6) != 6));
  static_assert(same<decltype(A<3, 4>::s<1>()), X<4>>);
  checks.check("static-member-result", !(A<3, 4>::s<0>().v != 3));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
