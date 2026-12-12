// #1708: list-initialization deduces from the initializer-list guides first, with the whole list
// as their one argument; the other guides are considered only when none is viable
// ([over.match.class.deduct]/1, [over.match.list]/1). A guide whose deduction would instantiate
// an ill-formed class (`Traits<int>` here) is then never tried.
#include <initializer_list>

template <class A, class B> struct same { static constexpr bool value = false; };
template <class A> struct same<A, A> { static constexpr bool value = true; };

template <class T> struct Alloc { using value_type = T; using size_type = unsigned long; };
template <class A> struct Traits {
  using value_type = typename A::value_type;
  using size_type = typename A::size_type;
};

template <class T, class A = Alloc<T>> struct Vec {
  Vec(typename Traits<A>::size_type n, const T&, const A& = A()) : size(int(n)), from_list(false) {}
  Vec(std::initializer_list<T> il) : size(int(il.size())), from_list(true) {}
  int size;
  bool from_list;
};

// Two elements fit both guides: the initializer-list guide wins in phase 1.
template <class T> struct Pair {
  Pair(std::initializer_list<T> il) : n(int(il.size())) {}
  Pair(T, T) : n(-1) {}
  int n;
};

// No initializer-list guide is viable: phase 2 uses the elements.
template <class T> struct Two {
  Two(std::initializer_list<int*>) : n(-1) {}
  Two(T a, T b) : n(int(a + b)) {}
  int n;
};

// An initializer-list guide whose other parameters have default arguments counts too.
template <class T> struct Defaulted {
  Defaulted(std::initializer_list<T> il, int scale = 10) : n(int(il.size()) * scale) {}
  Defaulted(T, T, T) : n(-1) {}
  int n;
};

// A non-template initializer-list guide takes the whole list as its one argument too.
template <class T> struct Explicit {
  Explicit(std::initializer_list<T> il) : n(int(il.size())) {}
  Explicit(T, T) : n(-1) {}
  int n;
};
Explicit(std::initializer_list<int>) -> Explicit<long>;

int main() {
  Vec v{1, 2, 3};
  static_assert(same<decltype(v), Vec<int, Alloc<int>>>::value);
  if (v.size != 3 || !v.from_list) return 1;
  Pair p{1, 2};
  static_assert(same<decltype(p), Pair<int>>::value);
  if (p.n != 2) return 2;
  Two t{3, 4};
  static_assert(same<decltype(t), Two<int>>::value);
  if (t.n != 7) return 3;
  Defaulted d{1L, 2L, 3L};
  static_assert(same<decltype(d), Defaulted<long>>::value);
  if (d.n != 30) return 4;
  Pair q = {5, 6, 7};
  if (q.n != 3) return 5;
  Explicit e{1, 2};
  static_assert(same<decltype(e), Explicit<long>>::value);
  Explicit f = {1, 2, 3};
  static_assert(same<decltype(f), Explicit<long>>::value);
  return e.n == 2 && f.n == 3 ? 0 : 6;
}
