// #1154 [class.virtual], Itanium C++ ABI §2.4: a dynamic class whose bases are not polymorphic
// has its own vptr at offset zero and its bases after it; a private dynamic base is primary and
// shares its vptr. Conversions to a base at a nonzero offset keep a null pointer null.
// EXIT: 0

struct E { int e = 10; };
struct Empty {};
struct D : E { virtual int f() { return 1 + e; } int d = 2; };
struct S : Empty { virtual int s() { return 4; } };
struct P : private D { int f() override { return 20 + D::f(); } int g() { return f(); } };
struct M : E, Empty { virtual int m() { return e + 5; } };

static_assert(sizeof(D) == 16 && sizeof(S) == 8 && sizeof(P) == 16 && sizeof(M) == 16);

int via_base(E* p) { return p ? p->e : -1; }
int call(D& d) { return d.f(); }

int main() {
  D d;
  S s;
  P p;
  M m;
  if (call(d) != 11 || s.s() != 4 || p.g() != 31 || m.m() != 15) return 1;
  // The base subobject follows the vptr.
  if (static_cast<void*>(static_cast<E*>(&d)) != static_cast<void*>(reinterpret_cast<char*>(&d) + 8)) return 2;
  if (via_base(&d) != 10 || via_base(&m) != 10) return 3;
  D* none = nullptr;
  if (via_base(none) != -1) return 4;
  E* back = &d;
  if (static_cast<D*>(back) != &d || static_cast<D*>(back)->f() != 11) return 5;
  E* null_base = nullptr;
  if (static_cast<D*>(null_base) != nullptr) return 6;
  return 0;
}
