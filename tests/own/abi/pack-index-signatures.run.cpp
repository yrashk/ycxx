// CHECKS: at pick a by-member last peer
#include "../coverage-checks.h"
// #297: function templates whose signatures hold pack-index-specifiers, mangled `Dy <type>
// <expression>` (Itanium C++ ABI §5.1.5) and a substitution candidate. The Clang peer only
// declares `at`, `pick`, `A<1>::f`, `by_member`, `by_variable` and `last`, where Clang and GCC
// agree, so its calls link against the specializations this object defines.
// PEER: pack-index-signatures-peer.cpp
// EXIT: 0
template<int I, class... T> T...[I] at(T... t) { return 7; }
template<int I, class... T> int pick(T...[I] x, T...[I]* p, T... t) { return x + (p ? 1 : 0); }
// A value-dependent index other than a lone parameter is its expression: `srT_5value`, `3idxIT_E`,
// `misZT_Li1E`.
template<unsigned long N> struct ic { static constexpr unsigned long value = N; };
template<class... T> struct list {};
template<class T> constexpr unsigned long idx = sizeof(T) == 1 ? 0 : 1;
template<class J, class... T> T...[J::value] by_member(J, list<T...>) { return 12; }
template<class J, class... T> T...[idx<J>] by_variable(J, list<T...>) { return 13; }
template<class... T> T...[sizeof...(T) - 1] last(list<T...>) { return 14; }
// The index a class template's parameter, substituted: a literal of that parameter's type, `Li1E`.
template<int I> struct A { template<class... U> static U...[I] f(U... u) { return 9; } };
// The parameter's own type, not its promotion (`Lb1E`, `Lc1E`), also when parenthesized.
template<bool I> struct B { template<class... U> static U...[I] f(U... u) { return 10; } };
template<char I> struct C { template<class... U> static U...[(I)] f(U... u) { return 11; } };

int peer();

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  checks.fail_if("at", (at<1>(1.5, 2) != 7 || at<0>(3, 'c') != 7) ? true : false);
  int x = 4;
  checks.fail_if("pick", (pick<0, int, char>(4, &x, 1, 'a') != 5) ? true : false);
  checks.fail_if("a", (A<1>::f(1, 'c') != 9 || B<true>::f(1, 'c') != 10 || C<1>::f(1, 'c') != 11) ? true : false);
  checks.fail_if("by-member", (by_member(ic<1>{}, list<char, long>{}) != 12 || by_variable('a', list<short, int>{}) != 13) ? true : false);
  checks.fail_if("last", (last(list<char, int>{}) != 14) ? true : false);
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
