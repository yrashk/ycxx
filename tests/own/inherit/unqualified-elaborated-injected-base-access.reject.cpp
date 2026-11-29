// #1590: [basic.lookup.elab], [class.access.general], [class.access.base]/5:
// Unqualified elaborated-type-specifier naming an inaccessible private base's injected-class-name.
// XFAIL: gcc GCC 16.2 accepts unqualified elaborated lookup of a private base's injected-class-name.
// XFAIL: clang Clang 23.1.5 accepts unqualified elaborated lookup of a private base's injected-class-name.

namespace N {
template <class T>
struct B {
  T v{};
};
}  // namespace N

struct Priv : private N::B<int> {};

struct Der : Priv {
  struct B* p;  //! error
};
