// #3738: a cast to a dependent type is type-dependent ([temp.dep.expr]/3), so an operator taking
// it finds a hidden friend by argument-dependent lookup at instantiation ([temp.dep.candidate],
// [over.match.oper]/3). libycxx's ranges::less forwards with `static_cast<_Tp&&>(t) < ...`.
// EXIT: 0
template <class T> bool same(T& t, T& u) { return static_cast<T&>(t) == static_cast<T&>(u); }
template <class T, class U> bool differ(T&& t, U&& u) { return static_cast<T&&>(t) != static_cast<U&&>(u); }
template <class T> bool less(const T& t, const T& u) { return const_cast<T&>(t) < (T)u; }

namespace n {
struct It {
  int* p;
  friend bool operator==(const It& a, const It& b) { return a.p == b.p; }
  friend bool operator<(const It& a, const It& b) { return a.p < b.p; }
};
}

int main() {
  int x[2];
  n::It a{x}, b{x + 1};
  if (!same(a, a) || same(a, b)) return 1;
  if (!differ(a, n::It{x + 1}) || differ(n::It{x}, a)) return 2;
  return less(a, b) && !less(b, a) ? 0 : 3;
}
