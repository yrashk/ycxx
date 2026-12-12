// Peer of dynamic-cast-interop.run.cpp, compiled by Clang.
#include "dynamic-cast-interop.h"
Root::~Root() {}
int Root::id() const { return 0; }
int Remote::id() const { return 2; }
int Both::id() const { return 3; }
extern "C" {
Root* peer_make_remote() { return new Remote; }
Root* peer_make_both() { return new Both; }
void peer_destroy(Root* object) { delete object; }
// Casts an object whose table either compiler emitted.
const Local* peer_as_local(const Root& object) { return dynamic_cast<const Local*>(&object); }
}
