// The other side of pack-index-signatures.run.cpp, compiled by Clang: declarations only.
template<int I, class... T> T...[I] at(T... t);
template<int I, class... T> int pick(T...[I] x, T...[I]* p, T... t);
template<int I> struct A { template<class... U> static U...[I] f(U... u); };
template<bool I> struct B { template<class... U> static U...[I] f(U... u); };
template<char I> struct C { template<class... U> static U...[(I)] f(U... u); };
template<unsigned long N> struct ic { static constexpr unsigned long value = N; };
template<class... T> struct list {};
template<class T> constexpr unsigned long idx = sizeof(T) == 1 ? 0 : 1;
template<class J, class... T> T...[J::value] by_member(J, list<T...>);
template<class J, class... T> T...[idx<J>] by_variable(J, list<T...>);
template<class... T> T...[sizeof...(T) - 1] last(list<T...>);

int peer() {
  int x = 4;
  if (at<1>(1.5, 2) != 7 || at<0>(3, 'c') != 7) return 11;
  if (pick<0, int, char>(4, &x, 1, 'a') != 5) return 12;
  if (A<1>::f(1, 'c') != 9 || B<true>::f(1, 'c') != 10 || C<1>::f(1, 'c') != 11) return 13;
  if (by_member(ic<1>{}, list<char, long>{}) != 12 || by_variable('a', list<short, int>{}) != 13) return 14;
  if (last(list<char, int>{}) != 14) return 15;
  return 0;
}
