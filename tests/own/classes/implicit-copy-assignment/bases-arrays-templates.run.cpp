// The implicit copy assignment assigns each direct base, then each member, with the operator
// overload resolution selects for it; an array element by element ([class.copy.assign]/12, #360).
struct A {
  int v = 0;
  int n = 0;
  A& operator=(const A& o) {
    v = o.v + 1000;
    ++n;
    return *this;
  }
};
struct M : A {};
struct N { A a; };
struct Arrays { A arr[2]; int k[3]; };
template <class T> struct Box { T value; };
template <class T> struct Derived : T { int w = 0; };
struct Outer { struct Inner { A a; int x[2]; }; Inner i; };

// A base whose own copy assignment is user-declared and defaulted.
struct C { int v = 1; };
struct S { C c; S& operator=(const S&) = default; };
struct F : S {};

// Constant evaluation runs the selected operators too.
struct K {
  int v;
  constexpr K& operator=(const K& o) {
    v = o.v + 1;
    return *this;
  }
};
struct HoldsK { K k[2]; int x; };
constexpr int assigned() {
  HoldsK a{{{1}, {2}}, 3}, b{{{0}, {0}}, 0};
  b = a;
  return b.k[1].v + b.x;
}
static_assert(assigned() == 6);

int main() {
  M m, n;
  m.v = 1;
  n = m;
  N x, y;
  x.a.v = 1;
  y = x;
  if (n.v + y.a.v != 2002) return 1;
  Arrays p, q;
  p.arr[1].v = 5;
  p.k[2] = 7;
  q = p;
  if (q.arr[1].v != 1005 || q.arr[0].n != 1 || q.k[2] != 7) return 2;
  Box<A> b1, b2;
  b1.value.v = 3;
  b2 = b1;
  if (b2.value.v != 1003) return 3;
  Derived<A> d1, d2;
  d1.v = 3;
  d1.w = 4;
  d2 = d1;
  if (d2.v != 1003 || d2.w != 4) return 4;
  F f1, f2;
  f2.c.v = 2;
  f1 = f2;
  if (f1.c.v != 2) return 5;
  Outer o1, o2;
  o1.i.a.v = 1;
  o2 = o1;
  if (o2.i.a.v != 1001) return 6;
  // The result is the left operand.
  Derived<A> r1, r2, r3;
  r3.w = 9;
  Derived<A>& r = (r1 = r2 = r3);
  if (&r != &r1 || r1.w != 9) return 7;
  return 0;
}
// EXIT: 0
