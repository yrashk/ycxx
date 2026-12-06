// CHECKS: call static-cast-static-cast via-base-10 via-base-negative-1 static-cast-back
// CHECKS: static-cast-null-base-null
#include "../../coverage-checks.h"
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

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  D d;
  S s;
  P p;
  M m;
  checks.fail_if("call", (call(d) != 11 || s.s() != 4 || p.g() != 31 || m.m() != 15) ? true : false);
  // The base subobject follows the vptr.
  checks.fail_if("static-cast-static-cast", (static_cast<void*>(static_cast<E*>(&d)) != static_cast<void*>(reinterpret_cast<char*>(&d) + 8)) ? true : false);
  checks.fail_if("via-base-10", (via_base(&d) != 10 || via_base(&m) != 10) ? true : false);
  D* none = nullptr;
  checks.fail_if("via-base-negative-1", (via_base(none) != -1) ? true : false);
  E* back = &d;
  checks.fail_if("static-cast-back", (static_cast<D*>(back) != &d || static_cast<D*>(back)->f() != 11) ? true : false);
  E* null_base = nullptr;
  checks.fail_if("static-cast-null-base-null", (static_cast<D*>(null_base) != nullptr) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
