// A qualified mem-initializer-id must name a direct or virtual base or the constructor's class
// ([class.base.init]/2); a dependent one is checked in an instantiation. (#1760)
namespace n {
struct A { A(int) {} };
struct B { B(int) {} };
using I = int;
template <class T> struct T1 { T1(int) {} };
}  // namespace n
struct D : n::A {
  D() : n::A(1), n::B(2) {} //! error
};
struct E : n::A {
  E() : n::A(1), n::I(2) {} //! error
};
struct F : n::A {
  F() : n::A(1), n::Missing(2) {} //! error
};
template <class T> struct G : n::T1<T> {
  G() : n::T1<T>(1), n::T1<long>(2) {} //! error
};
G<int> g;
int main() { return 0; }
