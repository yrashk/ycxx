// CHECKS: function handler quiet volatile chain class-pointer shade level array member const-member
#include "../coverage-checks.h"
// [expr.typeid], [type.info], Itanium C++ ABI §2.9.3, §2.9.5, mixed-object ABI (DECISIONS §5.4):
// the descriptors of compound types have vague linkage, so the ones ycxx and Clang emit for one
// type are one object after the link, with the same name.
// PEER: typeid-compound-interop-peer.cpp
#include "typeid-compound-interop.h"
#include <typeinfo>

static bool same(const char* a, const char* b) {
  while (*a && *a == *b) {
    ++a;
    ++b;
  }
  return *a == *b;
}

static bool shared(const std::type_info& own, const void* peer, const char* name) {
  return &own == peer && own == *static_cast<const std::type_info*>(peer) && same(own.name(), name);
}

using Coverage = ycxx_test::Checks<11>;

static int exercise(Coverage& checks) {
  checks.check("function", shared(typeid(int(int, int)), peer_function(), "FiiiE"));
  checks.check("handler", shared(typeid(Handler), peer_handler(), "PFiiiE"));
  checks.check("quiet", shared(typeid(Quiet), peer_quiet(), "PDoFvvE"));
  checks.check("volatile", shared(typeid(volatile int*), peer_volatile(), "PVi"));
  checks.check("chain", shared(typeid(const Shared* const*), peer_chain(), "PKPK6Shared"));
  checks.check("class-pointer", shared(typeid(Shared*), peer_class_pointer(), "P6Shared"));
  checks.check("shade", shared(typeid(Shade), peer_shade(), "5Shade"));
  checks.check("level", shared(typeid(Level), peer_level(), "5Level"));
  checks.check("array", shared(typeid(Shared[3]), peer_array(), "A3_6Shared"));
  checks.check("member", shared(typeid(int Shared::*), peer_member(), "M6Sharedi"));
  checks.check("const-member", shared(typeid(const Handler Shared::*), peer_const_member(), "M6SharedKPFiiiE"));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
