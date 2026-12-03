// GCC's thread-locals with their alignments, in a hosted link (tls.cpp).
#include <cstdint>
thread_local int peer_a = 11;
alignas(64) thread_local long peer_b = 22;
thread_local char peer_c[100];
alignas(32) thread_local int peer_d = 33;
extern "C" int peer_tls_check() {
  int bad = 0;
  if (peer_a != 11) bad |= 1;
  if (peer_b != 22) bad |= 2;
  if (reinterpret_cast<std::uintptr_t>(&peer_b) % 64) bad |= 4;
  peer_c[99] = 5;
  if (peer_c[99] != 5) bad |= 8;
  if (peer_d != 33 || reinterpret_cast<std::uintptr_t>(&peer_d) % 32) bad |= 16;
  return bad;
}
extern "C" void* peer_tls_address(int which) {
  return which == 0 ? static_cast<void*>(&peer_a) : which == 1 ? static_cast<void*>(&peer_b) : static_cast<void*>(&peer_d);
}
extern "C" unsigned long thread_pointer() {
  unsigned long tp;
  asm("mrs %0, tpidr_el0" : "=r"(tp));
  return tp;
}
