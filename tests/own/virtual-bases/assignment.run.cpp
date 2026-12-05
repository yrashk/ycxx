// #1780 [class.copy.assign]/12: the implicit copy and move assignments of a class with virtual
// bases assign its direct bases, virtual ones included, then its members. Whether a shared
// virtual base is assigned more than once is unspecified; GCC and Clang assign it once per class
// that names it as a direct base, and so does ycxx. The object's vptrs are not assigned.
// EXIT: 0
int trace[32];
int n;
void log(int v) { trace[n++] = v; }
struct A {
  int a = 1;
  A& operator=(const A& o) { a = o.a; log(10 + a); return *this; }
  A& operator=(A&& o) { a = o.a; log(20 + a); return *this; }
};
struct M {
  int m = 0;
  M& operator=(const M& o) { m = o.m; log(30 + m); return *this; }
};
struct B : virtual A { int b = 2; M mb; virtual int f() { return b; } };
struct C : virtual A { int c = 3; virtual int g() { return c; } };
struct D : B, C { int d = 4; int f() override { return d; } int g() override { return 100 + d; } };
// Nothing polymorphic, a virtual base of a virtual base.
struct P { int p = 1; };
struct Q : virtual P { int q = 2; };
struct R : virtual Q { int r = 3; };
static_assert(!__is_trivially_assignable(B&, const B&));
static_assert(!__is_trivially_assignable(Q&, const Q&));
static_assert(__is_assignable(D&, D&&));
int main() {
  D x, y;
  y.a = 7;
  y.b = 8;
  y.c = 9;
  y.d = 6;
  y.mb.m = 3;
  x = y;
  // `B`'s assigns `A`, then `mb`; `C`'s assigns `A` again.
  if (n != 3 || trace[0] != 17 || trace[1] != 33 || trace[2] != 17) return 1;
  if (x.a != 7 || x.b != 8 || x.c != 9 || x.d != 6 || x.mb.m != 3) return 2;
  n = 0;
  y.a = 5;
  x = static_cast<D&&>(y);
  if (n != 3 || trace[0] != 25 || trace[1] != 33 || trace[2] != 25 || x.a != 5) return 3;
  // Through a base reference, `B`'s assignment keeps the object's own vptrs.
  B plain;
  plain.b = 11;
  B& bx = x;
  bx = plain;
  C& cx = x;
  if (x.b != 11 || bx.f() != 6 || cx.g() != 106 || x.c != 9) return 4;
  R r1, r2;
  r2.p = 4;
  r2.q = 5;
  r2.r = 6;
  r1 = r2;
  if (r1.p != 4 || r1.q != 5 || r1.r != 6) return 5;
  Q& qr = r1;
  qr = Q{};
  if (r1.p != 1 || r1.q != 2 || r1.r != 6) return 6;
  return 0;
}
