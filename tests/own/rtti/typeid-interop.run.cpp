// CHECKS: shared box fundamental pointer peer-key own-key own-table peer-table remote-name
#include "../coverage-checks.h"
// [expr.typeid], Itanium C++ ABI §2.9.1, §2.9.5, mixed-object ABI (DECISIONS §5.4): the type_info
// objects ycxx names and emits are the ones a Clang object names. A class without a key
// function has a weak descriptor in each object, and the link keeps one; a class with a key
// function has its descriptor where the key function is defined; the runtime defines the
// fundamental types'. Each compiler's typeid reads the other's virtual tables.
// PEER: typeid-interop-peer.cpp
#include "typeid-interop.h"
#include <typeinfo>

int Local::id() const { return 1; }

static bool same(const char* a, const char* b) {
  while (*a && *a == *b) {
    ++a;
    ++b;
  }
  return *a == *b;
}

using Coverage = ycxx_test::Checks<9>;

static int exercise(Coverage& checks) {
  checks.check("shared", &typeid(Shared) == peer_type_shared() && same(typeid(Shared).name(), "6Shared"));
  checks.check("box", &typeid(Box<int>) == peer_type_box() && same(typeid(Box<int>).name(), "3BoxIiE"));
  checks.check("fundamental", &typeid(int) == peer_type_int());
  checks.check("pointer", &typeid(const char*) == peer_type_pointer());
  checks.check("peer-key", &typeid(Root) == peer_type_root());
  checks.check("own-key", &typeid(Local) == peer_type_local());
  Local local;
  const Root& as_root = local;
  checks.check("own-table", peer_dynamic(local) == &typeid(Local) && &typeid(as_root) == &typeid(Local));
  Root* remote = peer_make_remote();
  checks.check("peer-table", &typeid(*remote) == peer_dynamic(*remote) && typeid(*remote) != typeid(Root));
  checks.check("remote-name", same(typeid(*remote).name(), "6Remote"));
  peer_destroy(remote);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
