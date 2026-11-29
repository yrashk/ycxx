// #1747: an anonymous union's members are named as the enclosing class's ([class.union.anon]/1):
// in its member functions, through `.` and `->`, in mem-initializers ([class.base.init]/2), and in
// offsetof. The union is an element of the class's aggregate initialization ([dcl.init.aggr]).
#include <stddef.h>
struct S {
  int n;
  union { int i; char c[4]; };
  int t;
  int get() const { return i; }
  void set(int v) { i = v; }
};
struct Ctor {
  int n;
  union { int i; float f; };
  Ctor() : n(1), i(2) {}
  explicit Ctor(float x) : n(3), f(x) {}
};
class Hidden {
  union { int secret; char raw[4]; };
public:
  Hidden() : secret(42) {}
  int get() const { return secret; }
};
struct Dmi { int k; union { int a = 5; int b; }; };
struct Wide { char c; union { double d; char x; }; char e; };
struct Two { union { short s; }; char m; union { long long l; char b[3]; }; };
S make() { return S{1, {2}, 3}; }
int main() {
  S a{1, {2}, 3};
  if (a.n != 1 || a.i != 2 || a.t != 3 || a.get() != 2) return 1;
  S b{4, 5, 6};  // brace elision into the union's first member
  if (b.i != 5 || b.t != 6) return 2;
  S c{};
  if (c.n != 0 || c.i != 0 || c.t != 0) return 3;
  S d = a;
  d.c[0] = 9;
  a = d;
  if (a.c[0] != 9 || make().i != 2) return 4;
  S* p = &a;
  p->set(11);
  if (p->c[0] != 11 || a.i != 11) return 5;
  const S k{7, {8}, 9};
  if (k.i != 8) return 6;
  Ctor x;
  Ctor y(1.5f);
  if (x.n != 1 || x.i != 2 || y.n != 3 || y.f != 1.5f) return 7;
  if (Hidden().get() != 42) return 8;
  Dmi m{};
  if (m.a != 5) return 9;
  if (sizeof(S) != 12 || offsetof(S, i) != 4 || offsetof(S, c) != 4 || offsetof(S, t) != 8) return 10;
  if (sizeof(Wide) != 24 || offsetof(Wide, d) != 8 || offsetof(Wide, x) != 8 || offsetof(Wide, e) != 16) return 11;
  if (sizeof(Two) != 16 || offsetof(Two, m) != 2 || offsetof(Two, l) != 8 || offsetof(Two, b) != 8) return 12;
  if (sizeof(S::i) != 4) return 13;
  S z{.n = 1, .i = 2, .t = 3};  // a designator naming a variant member ([dcl.init.aggr]/3.1)
  if (z.n != 1 || z.i != 2 || z.t != 3) return 14;
  return 0;
}
