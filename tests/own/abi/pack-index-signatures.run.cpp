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

int main() {
  if (at<1>(1.5, 2) != 7 || at<0>(3, 'c') != 7) return 1;
  int x = 4;
  if (pick<0, int, char>(4, &x, 1, 'a') != 5) return 2;
  if (A<1>::f(1, 'c') != 9 || B<true>::f(1, 'c') != 10 || C<1>::f(1, 'c') != 11) return 3;
  if (by_member(ic<1>{}, list<char, long>{}) != 12 || by_variable('a', list<short, int>{}) != 13) return 4;
  if (last(list<char, int>{}) != 14) return 5;
  return peer();
}
