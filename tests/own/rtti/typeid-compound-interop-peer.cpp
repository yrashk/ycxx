// Peer of typeid-compound-interop.run.cpp, compiled by Clang.
#include "typeid-compound-interop.h"
#include <typeinfo>
extern "C" {
const void* peer_function() { return &typeid(int(int, int)); }
const void* peer_handler() { return &typeid(Handler); }
const void* peer_quiet() { return &typeid(Quiet); }
const void* peer_volatile() { return &typeid(volatile int*); }
const void* peer_chain() { return &typeid(const Shared* const*); }
const void* peer_class_pointer() { return &typeid(Shared*); }
const void* peer_shade() { return &typeid(Shade); }
const void* peer_level() { return &typeid(Level); }
const void* peer_array() { return &typeid(Shared[3]); }
const void* peer_member() { return &typeid(int Shared::*); }
const void* peer_const_member() { return &typeid(const Handler Shared::*); }
}
