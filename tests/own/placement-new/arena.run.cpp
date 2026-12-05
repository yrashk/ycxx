// [expr.new]: a new-placement passes its arguments after the size to a user-declared placement
// allocation function, for a single object and for an array, evaluated once and before the
// new-initializer. One with a non-throwing exception specification may return null, and the
// object is then not initialized ([expr.new]/20). The peer, compiled by the oracle, defines two
// of the functions and calls the one defined here.
// PEER: arena-peer.cpp
// EXIT: 0
using Size = decltype(sizeof(0));
struct Arena {
  alignas(16) unsigned char storage[256];
  Size used;
  int requests;
  int last_tag;
};
void* operator new(Size bytes, int tag, const Arena& arena);
void* operator new[](Size bytes, Arena* a, long tag) noexcept;

static int marks;
void* operator new(Size bytes, Arena& a, char mark) noexcept {
  ++a.requests;
  a.last_tag = mark;
  if (mark == 'x') return nullptr;
  ++marks;
  void* p = a.storage + a.used;
  a.used += (bytes + 15) / 16 * 16;
  return p;
}
extern "C" short* peer_places(Arena& a);

static int trace;
static int step(int digit, int value) noexcept {
  trace = trace * 10 + digit;
  return value;
}

template <class T> T* zeroed(Arena& a, long tag, Size n) { return new (&a, tag) T[n](); }

Arena arena;

int main() {
  int* one = new (step(1, 7), arena) int(step(2, 40));
  if (static_cast<void*>(one) != arena.storage || *one != 40) return 10;
  if (trace != 12 || arena.requests != 1 || arena.last_tag != 7) return 11;

  Size n = 3;
  long* many = new (&arena, 9L) long[n];
  if (static_cast<void*>(many) != arena.storage + 16 || arena.last_tag != 9) return 12;
  if (static_cast<unsigned char*>(static_cast<void*>(many))[23] != 0xa5) return 13;

  if (zeroed<long>(arena, -1, n) != nullptr || arena.requests != 3) return 14;
  long* zeros = zeroed<long>(arena, 4, n);
  if (static_cast<void*>(zeros) != arena.storage + 48 || zeros[0] || zeros[1] || zeros[2]) return 15;

  trace = 0;
  if (new (arena, 'x') int(step(3, 1)) != nullptr || trace != 0) return 16;
  short* mine = new (arena, 'm') short(step(4, 5));
  if (static_cast<void*>(mine) != arena.storage + 80 || *mine != 5 || trace != 4) return 17;

  short* theirs = peer_places(arena);
  if (static_cast<void*>(theirs) != arena.storage + 96 || *theirs != 12) return 18;
  return marks == 2 && arena.requests == 7 && arena.last_tag == 'p' ? 0 : 19;
}
