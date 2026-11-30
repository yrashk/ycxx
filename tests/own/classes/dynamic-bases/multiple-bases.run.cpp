// #1154 [class.mi], [class.virtual], Itanium C++ ABI §2.4, §2.5.2: the first dynamic base is
// primary and allocated first; the other dynamic bases have secondary tables, whose entries
// adjust `this` to the final overrider's class. Virtual calls through every base, overriders of
// a secondary base's functions, an implicit virtual destructor from a secondary base, and
// nested secondary tables.
// EXIT: 0

struct E { int e = 10; };
struct A { virtual int a() { return 1; } virtual ~A() {} int x = 3; };
struct B { virtual int b() { return 2; } virtual int bb() { return 20; } int y = 4; };
struct C : A, B { int b() override { return 30 + y + z; } virtual int c() { return 7; } int z = 5; };
struct M : E, A { int a() override { return 70 + e; } };  // A primary, at offset zero
struct V { virtual ~V() {} };
struct W : A, V { int w = 1; };                            // its destructor overrides V's only
struct Y { virtual int y() { return 100; } };
struct Z { virtual int z() { return 200; } };
struct X : Y, Z { int z() override { return 210; } };
struct Q : A, X { int z() override { return 220; } int y() override { return 110; } };

static_assert(sizeof(C) == 32 && sizeof(M) == 16 && sizeof(W) == 32 && sizeof(Q) == 32);

int call_b(B& b) { return b.b() * 100 + b.bb(); }
int call_a(A* a) { return a ? a->a() : -1; }
int call_z(Z& z) { return z.z(); }
int call_y(Y& y) { return y.y(); }

int main() {
  C c;
  M m;
  Q q;
  if (call_b(c) != 3920 || c.b() != 39 || c.bb() != 20 || c.c() != 7) return 1;
  if (call_a(&c) != 1 || call_a(&m) != 80) return 2;
  // B is at offset 16 in C, and A at 0 in M even though E is declared first.
  B* pb = &c;
  if (reinterpret_cast<char*>(pb) - reinterpret_cast<char*>(&c) != 16) return 3;
  if (static_cast<void*>(static_cast<A*>(&m)) != static_cast<void*>(&m)) return 4;
  C* none = nullptr;
  B* null_b = none;
  if (null_b != nullptr) return 5;
  if (static_cast<C*>(pb) != &c) return 6;
  // Q's z overrides through X's secondary Z table (two adjustments) and Y's in X's primary.
  X& qx = q;
  if (call_z(q) != 220 || call_z(qx) != 220 || call_y(q) != 110 || qx.z() != 220) return 7;
  X x;
  if (call_z(x) != 210 || call_y(x) != 100) return 8;
  {
    W w;
    V& v = w;
    (void)v;
  }
  return 0;
}
