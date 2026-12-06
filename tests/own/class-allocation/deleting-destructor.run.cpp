// [class.dtor]/16, [expr.delete]/10, [class.free]: a virtual destructor's deleting entry releases
// the storage with the usual deallocation function lookup finds in its class's scope, as
// `delete this` in its destructor would: the class's own, unsized when it declares that one, or a
// base's, else the global one. The peer, compiled by the oracle, deletes this test's objects
// through their virtual destructors, so the deleting entries this test's compiler emits run
// (deleting through a virtual destructor is not supported in ycxx's own code yet, #931).
// PEER: deleting-destructor-peer.cpp
// STDOUT-CHECKS: class-delete base-class-delete sized-class-delete global-delete function-try-delete
// STDOUT: class B: 1
// STDOUT: base class B's for E: 1
// STDOUT: sized Z: 24
// STDOUT: global G: 1
// STDOUT: function-try-block W: 1
#include <cstddef>
#include <cstdio>
#include <cstdlib>

int b_deletes, e_deletes, z_bytes, global_deletes;

struct B {
  int v = 1;
  virtual ~B();
  static void* operator new(std::size_t n) { return std::malloc(n); }
  static void operator delete(void* p) {
    ++b_deletes;
    std::free(p);
  }
  // Not usual: never selected for a delete-expression ([basic.stc.dynamic.deallocation]/3).
  static void operator delete(void* p, int) { std::free(p); }
};
B::~B() {}

// The class's own operator delete is B's, found in its base class ([class.member.lookup]).
struct E : B {
  long w = 2;
  ~E() override;
};
E::~E() { ++e_deletes; }

// Only the sized form: it gets the object's size.
struct Z {
  long a = 0, b = 0;
  virtual ~Z();
  static void operator delete(void* p, std::size_t n) {
    z_bytes += int(n);
    std::free(p);
  }
};
Z::~Z() {}

// No class deallocation function: the global sized one.
struct G {
  virtual ~G();
};
G::~G() {}
void operator delete(void* p, std::size_t) noexcept {
  ++global_deletes;
  std::free(p);
}

// A function-try-block around the destructor's body ([except.pre]).
int w_deletes;
struct W {
  virtual ~W();
  static void operator delete(void* p) {
    ++w_deletes;
    std::free(p);
  }
};
W::~W() try {
} catch (...) {
}

B* make_b() { return new B; }
B* make_e() { return new E; }
Z* make_z() { return new Z; }
G* make_g() { return new G; }
W* make_w() { return new W; }

void peer_delete();

int main() {
  peer_delete();
  std::printf("class B: %d\n", b_deletes - e_deletes);
  std::printf("base class B's for E: %d\n", e_deletes);
  std::printf("sized Z: %d\n", z_bytes);
  std::printf("global G: %d\n", global_deletes);
  std::printf("function-try-block W: %d\n", w_deletes);
}
