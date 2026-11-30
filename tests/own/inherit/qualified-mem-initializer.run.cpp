// A mem-initializer-id may name a base by a qualified class-or-decltype ([class.base.init]/1-2):
// its nested-name-specifier is looked up as usual, and the class it names must be a direct or
// virtual base, or the constructor's class. (#1760)
namespace n {
struct L {
  struct facet {
    int r;
    facet(int x) : r(x) {}
  };
};
template <class T> struct B {
  T* p;
  B(T* q) : p(q) {}
};
namespace inner {
template <class C> struct Buf {
  C c;
  int k;
  Buf(C x, int y) : c(x), k(y) {}
};
}  // namespace inner
}  // namespace n
struct G {
  int g;
  G(int x) : g(x) {}
};

// A plain class, with a nested and a namespace-qualified base.
struct C : n::L::facet {
  explicit C(int r = 0) : n::L::facet(r) {}
};
struct L2 : n::L {};
struct E : n::L::facet {
  E() : L2::facet(3) {}  // the same class, named through a derived class
};
struct Global : ::G, n::L::facet {
  Global() : ::G(4), n::L::facet{5} {}
};

// A nondependent qualified base in a class template.
template <class T> struct P : n::L::facet {
  T t;
  P(T v) : n::L::facet(6), t(v) {}
};

// A dependent qualified base, also through a nested namespace and with braces.
template <class T> struct D : n::B<T> {
  T x;
  D() : n::B<T>(&x) {}
};
// A nondependent name of a dependent base, known only in an instantiation.
template <class T> struct H : n::B<T> {
  H(int* q) : n::B<int>(q) {}
};
using n::B;
template <class T> struct H2 : B<T> {
  H2(int* q) : B<int>(q) {}
};
template <class C> struct W : n::inner::Buf<C> {
  W(C c) : n::inner::Buf<C>{c, 7} {}
};
template <class C> struct V : ::n::inner::Buf<C> {
  template <class U> V(U c) : ::n::inner::Buf<C>(C(c), 8) {}
};

// Delegation through a qualified name of the class itself.
namespace m {
struct S {
  int v;
  S(int x) : v(x) {}
  S() : m::S(9) {}
};
}  // namespace m

int main() {
  C c(2);
  if (c.r != 2) return 1;
  if (E{}.r != 3) return 2;
  Global g;
  if (g.g != 4 || g.r != 5) return 3;
  P<long> p(10);
  if (p.r != 6 || p.t != 10) return 4;
  D<int> d;
  if (d.p != &d.x) return 5;
  int i = 0;
  H<int> h(&i);
  if (h.p != &i) return 9;
  H2<int> h2(&i);
  if (h2.p != &i) return 10;
  W<char> w('a');
  if (w.c != 'a' || w.k != 7) return 6;
  V<short> v(11);
  if (v.c != 11 || v.k != 8) return 7;
  if (m::S{}.v != 9) return 8;
  return 0;
}
