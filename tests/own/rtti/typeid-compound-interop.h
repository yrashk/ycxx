// Types shared by typeid-compound-interop.run.cpp (ycxx) and typeid-compound-interop-peer.cpp
// (Clang).
struct Shared { int value; };
enum Shade { light, dark };
enum class Level : short { low };
using Handler = int (*)(int, int);
using Quiet = void (*)() noexcept;

extern "C" {
const void* peer_function();
const void* peer_handler();
const void* peer_quiet();
const void* peer_volatile();
const void* peer_chain();
const void* peer_class_pointer();
const void* peer_shade();
const void* peer_level();
const void* peer_array();
const void* peer_member();
const void* peer_const_member();
}
