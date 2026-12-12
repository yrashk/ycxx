// #3849: the guides of a class template have the default template arguments of every declaration
// of it, as an explicit template argument list does ([temp.param]/12, [over.match.class.deduct]/1.1).
#include <initializer_list>

template <class A, class B> struct same { static constexpr bool value = false; };
template <class A> struct same<A, A> { static constexpr bool value = true; };

template <class T, class U = int> struct P;
template <class T, class U> struct P {
  P(T t) : v(t) {}
  T v;
  U u{};
};

namespace n { inline namespace v1 {
template <class T> struct Alloc { using value_type = T; };
template <class T, class A = Alloc<T>> struct Vec;
template <class T, class A> struct Vec {
  Vec(std::initializer_list<T> il) : size(int(il.size())) {}
  int size;
};
}}

int main() {
  P p(3);
  static_assert(same<decltype(p), P<int, int>>::value);
  P<long> q(4);
  n::Vec v{1, 2, 3};
  static_assert(same<decltype(v), n::Vec<int, n::Alloc<int>>>::value);
  return p.v + int(q.v) + p.u + v.size == 10 ? 0 : 1;
}
