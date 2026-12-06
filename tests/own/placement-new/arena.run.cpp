// CHECKS: static-cast-one trace static-cast-many static-cast-static-cast zeroed-null
// CHECKS: static-cast-zeros new-null static-cast-mine static-cast-theirs marks
#include "../coverage-checks.h"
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

using Coverage = ycxx_test::Checks<10>;

static int exercise(Coverage& checks) {
  int* one = new (step(1, 7), arena) int(step(2, 40));
  checks.fail_if("static-cast-one", (static_cast<void*>(one) != arena.storage || *one != 40) ? true : false);
  checks.fail_if("trace", (trace != 12 || arena.requests != 1 || arena.last_tag != 7) ? true : false);

  Size n = 3;
  long* many = new (&arena, 9L) long[n];
  checks.fail_if("static-cast-many", (static_cast<void*>(many) != arena.storage + 16 || arena.last_tag != 9) ? true : false);
  checks.fail_if("static-cast-static-cast", (static_cast<unsigned char*>(static_cast<void*>(many))[23] != 0xa5) ? true : false);

  checks.fail_if("zeroed-null", (zeroed<long>(arena, -1, n) != nullptr || arena.requests != 3) ? true : false);
  long* zeros = zeroed<long>(arena, 4, n);
  checks.fail_if("static-cast-zeros", (static_cast<void*>(zeros) != arena.storage + 48 || zeros[0] || zeros[1] || zeros[2]) ? true : false);

  trace = 0;
  checks.fail_if("new-null", (new (arena, 'x') int(step(3, 1)) != nullptr || trace != 0) ? true : false);
  short* mine = new (arena, 'm') short(step(4, 5));
  checks.fail_if("static-cast-mine", (static_cast<void*>(mine) != arena.storage + 80 || *mine != 5 || trace != 4) ? true : false);

  short* theirs = peer_places(arena);
  checks.fail_if("static-cast-theirs", (static_cast<void*>(theirs) != arena.storage + 96 || *theirs != 12) ? true : false);
  const int final_status = marks == 2 && arena.requests == 7 && arena.last_tag == 'p' ? 0 : 19;
  checks.check("marks", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
