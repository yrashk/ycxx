// #308: [over.match.funcs.general]/9 leaves out, for one argument, an inherited constructor whose
// first parameter is a reference to P when its class is P or a base of P, and P is the class
// constructed or a base of it. A copy of D then uses D's copy constructor, not a forwarding
// template deduced for D, nor A's constructor from `const D&`. Another reference parameter stays.
int which = 0;

struct A {
  A() {}
  template <class T> A(T&&) { which = 1; }
  A(const A&) { which = 2; }
};
struct D : A {
  using A::A;
  D() {}
};

struct E;
struct F {
  F() {}
  F(const E&) { which = 3; }
  F(const F&) { which = 4; }
};
struct E : F {
  using F::F;
  E() {}
};

struct Z {};
struct G : Z {
  int v;
  G(const Z&) : v(5) {}
  G(int x) : v(x) {}
};
struct H : G {
  using G::G;
};

int main() {
  D d1;
  D d2(d1);
  if (which != 2) return 10 + which;
  E e1;
  E e2(e1);
  if (which != 4) return 20 + which;
  Z z;
  H h(z);
  return h.v == 5 ? 0 : 30;
}
