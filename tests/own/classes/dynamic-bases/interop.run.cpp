// CHECKS: static-cast-c peer-check peer-cast d-b trace-2 trace-321 f-own peer-nonpublic peer-g
// CHECKS: peer-x y-y
#include "../../coverage-checks.h"
// #1154 Itanium C++ ABI §2.5.2, §2.9.5, §5.1.4.2, mixed-object ABI (DECISIONS §5.4): classes with
// several bases, tables and their this-adjusting entries split between this file and a Clang
// peer. The peer's dynamic_cast and typeid read the `__vmi_class_type_info` descriptors made
// here; the peer deletes objects made here through a secondary base, and its table for X uses the
// this-adjusting entry defined here with X::z.
// PEER: interop-peer.cpp
// EXIT: 0
#include "interop-peer.h"

int trace;
int A::a() { return 1; }
A::~A() { trace = trace * 10 + 1; }
int B::b() { return 2; }
B::~B() { trace = trace * 10 + 2; }
int C::b() { return 30 + y + z; }
int C::c() { return 7; }
C::~C() { trace = trace * 10 + 3; }
int F::a() { return 100 + e; }
int F::own() {
  C* c = this;
  A* a = this;
  B* b = this;
  return a->a() + c->c() + b->b();
}
int X::z() { return 20; }

int peer_check(B* b, A* a);
int peer_cast(B* b);
int peer_nonpublic(A* a);
B* peer_make_d();
void peer_delete(B* b);
int peer_g(G& g);
int peer_x();

using Coverage = ycxx_test::Checks<11>;

static int exercise(Coverage& checks) {
  C c;
  checks.fail_if("static-cast-c", (static_cast<B&>(c).b() != 39) ? true : false);
  checks.fail_if("peer-check", (peer_check(&c, &c) != 39 * 100 + 1) ? true : false);
  checks.fail_if("peer-cast", (peer_cast(&c) != 1) ? true : false);
  B* d = peer_make_d();
  checks.fail_if("d-b", (d->b() != 61) ? true : false);
  trace = 0;
  peer_delete(d);
  checks.fail_if("trace-2", (trace != 2) ? true : false);
  B* cb = new C;
  trace = 0;
  peer_delete(cb);  // C's deleting destructor through its secondary B table
  checks.fail_if("trace-321", (trace != 321) ? true : false);
  {
    F f;
    checks.fail_if("f-own", (f.own() != 110 + 7 + 39) ? true : false);
    checks.fail_if("peer-nonpublic", (peer_nonpublic(f.as_a()) != 1) ? true : false);
  }
  G g;
  checks.fail_if("peer-g", (peer_g(g) != 904) ? true : false);
  checks.fail_if("peer-x", (peer_x() != 20) ? true : false);
  X x;
  Y& y = x;
  checks.fail_if("y-y", (y.y() != 1 || x.z() != 20) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
