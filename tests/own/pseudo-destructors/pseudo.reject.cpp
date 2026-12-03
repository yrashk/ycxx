// #765 [expr.prim.id.dtor]/2: the type-name of a pseudo-destructor denotes the object's scalar
// type. [basic.life], [expr.const]: a constant evaluation can neither read the object afterwards
// nor end it again at the end of its scope.
using Int = int;
using Long = long;
using Array = int[2];
struct S {};
struct Pair { int x, y; };
void reject(int i, double* d, Array& a, S s) {
  i.~Long(); //! error
  d->~Int(); //! error
  a.~Array(); //! error
  i.~S(); //! error
  s.~Int(); //! error
  i.~Missing(); //! error
}
template <class T, class U> void mismatch(T* p) { p->~U(); } template void mismatch<int, long>(int*); //! error
constexpr int read() { int i = 1; i.~Int(); return i; } static_assert(read() == 1); //! error
constexpr int member() { Pair p{1, 2}; p.x.~Int(); return p.x; } static_assert(member() == 1); //! error
constexpr int twice() { int i = 1; i.~Int(); return 1; } static_assert(twice() == 1); //! error
struct C { int v = 1; constexpr ~C() {} }; constexpr int object() { C c; c.~C(); return 1; } static_assert(object() == 1); //! error
