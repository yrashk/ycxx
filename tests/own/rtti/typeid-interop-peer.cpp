// Peer of typeid-interop.run.cpp, compiled by Clang.
#include "typeid-interop.h"
#include <typeinfo>
Root::~Root() {}
int Root::id() const { return 0; }
int Remote::id() const { return 2; }
extern "C" {
const void* peer_type_shared() { return &typeid(Shared); }
const void* peer_type_box() { return &typeid(Box<int>); }
const void* peer_type_int() { return &typeid(int); }
const void* peer_type_pointer() { return &typeid(const char*); }
const void* peer_type_root() { return &typeid(Root); }
const void* peer_type_local() { return &typeid(Local); }
// Reads the type_info slot of a table either compiler emitted.
const void* peer_dynamic(const Root& object) { return &typeid(object); }
Root* peer_make_remote() { return new Remote; }
void peer_destroy(Root* object) { delete object; }
}
