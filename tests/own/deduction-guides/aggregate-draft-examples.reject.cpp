// #1707: the aggregate deduction candidate in the draft's examples of [over.match.class.deduct]
// (draft source/overloading.tex:1386 and :1562 at cplusplus/draft@65890fab817c). The full
// examples, tests/draft/over/over.match.class.deduct-1 and -2, also need guides through inherited
// constructors (#3760) and T&& of a class template parameter that is not a forwarding reference
// (#3762).
#include <cstddef>
template<class T, std::size_t N>
struct H {
  T array[N];
};
template<class T, std::size_t N>
struct I {
  volatile T array[N];
};
template<std::size_t N>
struct J {
  unsigned char array[N];
};

H h = { "abc" };    // OK, deduces H<char, 4> (not T = const char)
I i = { "def" };    // OK, deduces I<char, 4>
J j = { "ghi" };    //! error: cannot bind reference to array of unsigned char to array of char in deduction

template <typename T>
struct S {
  T x;
  T y;
};

template <typename T>
struct C {
  S<T> s;
  T t;
};

template <typename T>
struct D {
  S<int> s;
  T t;
};

C c1 = {1, 2};                  //! error: deduction failed
C c2 = {1, 2, 3};               //! error: deduction failed
C c3 = {{1u, 2u}, 3};           // OK, deduces C<int>

D d1 = {1, 2};                  //! error: deduction failed
D d2 = {1, 2, 3};               // OK, braces elided, deduces D<int>

template <typename T>
struct E {
  T t;
  decltype(t) t2;
};

E e1 = {1, 2};                  // OK, deduces E<int>

template <typename... T>
struct Types {};

template <typename... T>
struct F : Types<T...>, T... {};

struct X {};
struct Y {};
struct Z {};
struct W { operator Y(); };

F f1 = {Types<X, Y, Z>{}, {}, {}};      // OK, F<X, Y, Z> deduced
F f2 = {Types<X, Y, Z>{}, X{}, Y{}};    // OK, F<X, Y, Z> deduced
F f3 = {Types<X, Y, Z>{}, X{}, W{}};    //! error: conflicting types deduced; operator Y not considered
