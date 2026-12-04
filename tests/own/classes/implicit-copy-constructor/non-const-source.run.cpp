// [class.copy.ctor]/7 (#244): the implicit copy constructor of a class takes `X&` when a base or
// member can only be copied from a non-const lvalue, and copies through that subobject's copy.
struct M {
  int v = 0;
  M() {}
  M(M& o) : v(o.v + 1) {}
};
struct X { M m; X() {} };
struct Y : M { int k = 3; };
template <class T> struct Z { T t; };

int main() {
  X a;
  if (X b(a); b.m.v != 1) return 1;
  Y c;
  if (Y d(c); d.v != 1 || d.k != 3) return 2;
  Z<M> e;
  if (Z<M> f(e); f.t.v != 1) return 3;
  return 0;
}
